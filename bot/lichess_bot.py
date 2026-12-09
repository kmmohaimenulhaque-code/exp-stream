#!/usr/bin/env python3
"""Berkelium Chess Lichess bot bridge.

Plays on Lichess through the Bot API (berserk) with a local UCI engine
(python-chess). For a Lichess BOT account only. Never run this on a human
account: engine assistance there is cheating and gets the account banned.

Configuration comes from the environment or a `.env` file next to this
script (see `.env.example`). The token is never hardcoded or logged.
"""
from __future__ import annotations

import argparse
import logging
import os
import random
import sys
import threading
import time
from dataclasses import dataclass, field
from pathlib import Path

import chess
import chess.engine
import chess.polyglot

log = logging.getLogger("berkelium-bot")

BOT_DIR = Path(__file__).resolve().parent
PROJECT_DIR = BOT_DIR.parent


# --------------------------------------------------------------------------
# Configuration
# --------------------------------------------------------------------------

def load_dotenv(path: Path) -> None:
    """Minimal .env loader: KEY=VALUE lines, existing env wins."""
    if not path.is_file():
        return
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, _, value = line.partition("=")
        key, value = key.strip(), value.strip().strip("'\"")
        if key and key not in os.environ:
            os.environ[key] = value


def _bool(name: str, default: bool) -> bool:
    v = os.environ.get(name)
    return default if v is None else v.strip().lower() in ("1", "true", "yes", "on")


def _int(name: str, default: int) -> int:
    try:
        return int(os.environ.get(name, "") or default)
    except ValueError:
        log.warning("bad integer for %s, using %d", name, default)
        return default


@dataclass
class Config:
    token: str = ""
    engine_path: str = str(PROJECT_DIR / "engine" / "src" / "stockfish")
    threads: int = 1
    hash_mb: int = 256
    move_overhead_ms: int = 100
    ponder: bool = True
    syzygy_path: str = ""
    book_path: str = ""
    book_max_ply: int = 24
    # Optional strength cap. 0 = full strength (UCI_LimitStrength off).
    # Stockfish UCI_Elo range is 1320..3190.
    limit_elo: int = 0
    # Challenge rules
    accept_rated: bool = True
    accept_casual: bool = True
    speeds: tuple = ("bullet", "blitz", "rapid", "classical")
    min_initial_seconds: int = 60
    max_initial_seconds: int = 3600
    max_increment_seconds: int = 60
    max_concurrent_games: int = 1
    # Resign / draw
    resign_enabled: bool = True
    resign_cp: int = -1000        # resign at or below this score (our POV)
    resign_consecutive: int = 3   # ...for this many of our moves in a row
    resign_min_ply: int = 20
    draw_accept_cp: int = 50      # accept a draw offer at or below this score
    draw_offer_enabled: bool = False
    draw_offer_cp: int = 10       # offer when |score| <= this, late game
    draw_offer_min_ply: int = 80

    @classmethod
    def from_env(cls) -> "Config":
        load_dotenv(BOT_DIR / ".env")
        speeds = tuple(
            s.strip() for s in os.environ.get(
                "ACCEPT_SPEEDS", "bullet,blitz,rapid,classical").split(",")
            if s.strip())
        return cls(
            token=os.environ.get("LICHESS_TOKEN", "").strip(),
            engine_path=os.environ.get("ENGINE_PATH", cls.engine_path),
            threads=max(1, _int("ENGINE_THREADS", 1)),
            hash_mb=max(16, _int("ENGINE_HASH_MB", 256)),
            move_overhead_ms=max(0, _int("MOVE_OVERHEAD_MS", 100)),
            ponder=_bool("PONDER", True),
            syzygy_path=os.environ.get("SYZYGY_PATH", "").strip(),
            book_path=os.environ.get("BOOK_PATH", "").strip(),
            book_max_ply=_int("BOOK_MAX_PLY", 24),
            limit_elo=_int("LIMIT_ELO", 0),
            accept_rated=_bool("ACCEPT_RATED", True),
            accept_casual=_bool("ACCEPT_CASUAL", True),
            speeds=speeds,
            min_initial_seconds=_int("MIN_INITIAL_SECONDS", 60),
            max_initial_seconds=_int("MAX_INITIAL_SECONDS", 3600),
            max_increment_seconds=_int("MAX_INCREMENT_SECONDS", 60),
            max_concurrent_games=max(1, _int("MAX_CONCURRENT_GAMES", 1)),
            resign_enabled=_bool("RESIGN_ENABLED", True),
            resign_cp=_int("RESIGN_CP", -1000),
            resign_consecutive=max(1, _int("RESIGN_CONSECUTIVE", 3)),
            resign_min_ply=_int("RESIGN_MIN_PLY", 20),
            draw_accept_cp=_int("DRAW_ACCEPT_CP", 50),
            draw_offer_enabled=_bool("DRAW_OFFER_ENABLED", False),
            draw_offer_cp=_int("DRAW_OFFER_CP", 10),
            draw_offer_min_ply=_int("DRAW_OFFER_MIN_PLY", 80),
        )


# --------------------------------------------------------------------------
# Challenge rules (pure, unit-tested)
# --------------------------------------------------------------------------

def should_accept(challenge: dict, cfg: Config, active_games: int = 0):
    """Return (accept: bool, decline_reason: str)."""
    if active_games >= cfg.max_concurrent_games:
        return False, "later"
    variant = (challenge.get("variant") or {}).get("key", "standard")
    if variant != "standard":
        return False, "variant"
    rated = bool(challenge.get("rated"))
    if rated and not cfg.accept_rated:
        return False, "rated"
    if not rated and not cfg.accept_casual:
        return False, "casual"
    speed = challenge.get("speed", "")
    if speed not in cfg.speeds:
        return False, "timeControl"
    tc = challenge.get("timeControl") or {}
    if tc.get("type") == "clock":
        initial = tc.get("limit", 0)
        increment = tc.get("increment", 0)
        if not (cfg.min_initial_seconds <= initial <= cfg.max_initial_seconds):
            return False, "timeControl"
        if increment > cfg.max_increment_seconds:
            return False, "timeControl"
    elif tc.get("type") == "correspondence":
        return False, "timeControl"
    return True, ""


# --------------------------------------------------------------------------
# Engine wrapper
# --------------------------------------------------------------------------

@dataclass
class MoveChoice:
    move: chess.Move
    score_cp: int | None = None   # our POV; mate mapped to +/-100000
    ponder: chess.Move | None = None
    from_book: bool = False


def score_to_cp(score: chess.engine.PovScore | None, color: chess.Color):
    if score is None:
        return None
    rel = score.pov(color)
    if rel.is_mate():
        return 100000 if rel.mate() > 0 else -100000
    return rel.score()


class EnginePlayer:
    """One UCI engine process. Not thread-safe: one game per instance,
    except ponder analysis which runs while we wait for the opponent."""

    def __init__(self, cfg: Config):
        self.cfg = cfg
        self.engine: chess.engine.SimpleEngine | None = None
        self.book = None
        self._ponder_thread: threading.Thread | None = None
        self._ponder_analysis = None
        self._ponder_lock = threading.Lock()

    def start(self) -> str:
        path = self.cfg.engine_path
        if not Path(path).is_file():
            raise FileNotFoundError(f"engine binary not found: {path}")
        self.engine = chess.engine.SimpleEngine.popen_uci(path)
        options = {
            "Threads": self.cfg.threads,
            "Hash": self.cfg.hash_mb,
            "Move Overhead": self.cfg.move_overhead_ms,
            # "Ponder" is managed by python-chess itself and must not be
            # set via configure(); pondering is done in start_ponder().
        }
        if self.cfg.syzygy_path:
            if Path(self.cfg.syzygy_path).is_dir():
                options["SyzygyPath"] = self.cfg.syzygy_path
            else:
                log.warning("SYZYGY_PATH %s is not a directory, ignoring",
                            self.cfg.syzygy_path)
        if self.cfg.limit_elo:
            options["UCI_LimitStrength"] = True
            options["UCI_Elo"] = max(1320, min(3190, self.cfg.limit_elo))
        # Only set options the engine actually exposes.
        options = {k: v for k, v in options.items() if k in self.engine.options}
        if options:
            self.engine.configure(options)
        name = self.engine.id.get("name", path)
        log.info("engine ready: %s | options %s", name, options)
        if self.cfg.book_path:
            if Path(self.cfg.book_path).is_file():
                try:
                    self.book = chess.polyglot.open_reader(self.cfg.book_path)
                    log.info("polyglot book loaded: %s", self.cfg.book_path)
                except Exception:
                    log.exception("could not open book %s, playing without",
                                  self.cfg.book_path)
            else:
                log.warning("BOOK_PATH %s not found, playing without book",
                            self.cfg.book_path)
        return name

    def stop(self) -> None:
        self.stop_ponder()
        if self.book is not None:
            try:
                self.book.close()
            except Exception:
                pass
            self.book = None
        if self.engine is not None:
            try:
                self.engine.quit()
            except Exception:
                pass
            self.engine = None

    def book_move(self, board: chess.Board) -> chess.Move | None:
        if self.book is None or board.ply() >= self.cfg.book_max_ply:
            return None
        try:
            entries = list(self.book.find_all(board))
        except Exception:
            log.exception("book lookup failed")
            return None
        entries = [e for e in entries if e.move in board.legal_moves]
        if not entries:
            return None
        weights = [max(1, e.weight) for e in entries]
        return random.choices(entries, weights=weights, k=1)[0].move

    def choose_move(self, board: chess.Board, wtime_ms=None, btime_ms=None,
                    winc_ms=0, binc_ms=0) -> MoveChoice:
        self.stop_ponder()
        bm = self.book_move(board)
        if bm is not None:
            return MoveChoice(bm, from_book=True)
        if wtime_ms is not None and btime_ms is not None:
            limit = chess.engine.Limit(
                white_clock=max(0.01, wtime_ms / 1000.0),
                black_clock=max(0.01, btime_ms / 1000.0),
                white_inc=winc_ms / 1000.0,
                black_inc=binc_ms / 1000.0)
        else:
            limit = chess.engine.Limit(time=1.0)
        result = self.engine.play(board, limit, info=chess.engine.INFO_SCORE)
        if result.move is None:
            raise RuntimeError("engine returned no move")
        return MoveChoice(
            move=result.move,
            score_cp=score_to_cp(result.info.get("score"), board.turn),
            ponder=result.ponder)

    # -- pondering: analyse the expected reply position while opponent thinks
    def start_ponder(self, board_after_our_move: chess.Board,
                     ponder_move: chess.Move | None) -> None:
        if not self.cfg.ponder or ponder_move is None:
            return
        if ponder_move not in board_after_our_move.legal_moves:
            return
        board = board_after_our_move.copy()
        board.push(ponder_move)
        if board.is_game_over():
            return

        def run():
            try:
                with self.engine.analysis(board) as analysis:
                    with self._ponder_lock:
                        self._ponder_analysis = analysis
                    for _ in analysis:
                        pass
            except Exception:
                log.debug("ponder analysis ended", exc_info=True)
            finally:
                with self._ponder_lock:
                    self._ponder_analysis = None

        self._ponder_thread = threading.Thread(
            target=run, name="ponder", daemon=True)
        self._ponder_thread.start()

    def stop_ponder(self) -> None:
        with self._ponder_lock:
            analysis = self._ponder_analysis
        if analysis is not None:
            try:
                analysis.stop()
            except Exception:
                pass
        if self._ponder_thread is not None:
            self._ponder_thread.join(timeout=5)
            self._ponder_thread = None


# --------------------------------------------------------------------------
# Resign / draw policy (pure, unit-tested)
# --------------------------------------------------------------------------

@dataclass
class GamePolicy:
    cfg: Config
    bad_streak: int = 0
    last_score_cp: int | None = None

    def note_our_score(self, score_cp: int | None, ply: int) -> str:
        """Return 'resign', 'offer_draw' or '' after our move."""
        if score_cp is None:
            return ""
        self.last_score_cp = score_cp
        if score_cp <= self.cfg.resign_cp:
            self.bad_streak += 1
        else:
            self.bad_streak = 0
        if (self.cfg.resign_enabled and ply >= self.cfg.resign_min_ply
                and self.bad_streak >= self.cfg.resign_consecutive):
            return "resign"
        if (self.cfg.draw_offer_enabled and ply >= self.cfg.draw_offer_min_ply
                and abs(score_cp) <= self.cfg.draw_offer_cp):
            return "offer_draw"
        return ""

    def accept_draw_offer(self) -> bool:
        if self.last_score_cp is None:
            return True  # no eval yet (book phase): a draw is fine
        return self.last_score_cp <= self.cfg.draw_accept_cp


# --------------------------------------------------------------------------
# Lichess game loop
# --------------------------------------------------------------------------

class LichessBot:
    def __init__(self, cfg: Config):
        import berserk  # imported here so --selftest works without a token
        self.cfg = cfg
        self.client = berserk.Client(session=berserk.TokenSession(cfg.token))
        self.username = ""
        self.active: dict[str, threading.Thread] = {}
        self._lock = threading.Lock()

    # Draw offer/accept/decline: berserk's Bots client has no wrapper, so
    # call the Bot API endpoint through its requestor.
    def _draw(self, game_id: str, accept: bool) -> None:
        try:
            self.client.bots._r.post(
                f"/api/bot/game/{game_id}/draw/{str(accept).lower()}")
        except Exception:
            log.exception("draw request failed for game %s", game_id)

    def run(self) -> None:
        account = self.client.account.get()
        self.username = account.get("username", "")
        title = account.get("title", "")
        log.info("logged in as %s (title=%s)", self.username, title or "-")
        if title != "BOT":
            log.error("account %s is not a BOT account. Refusing to play: "
                      "upgrade a dedicated account to BOT first (see README).",
                      self.username)
            raise SystemExit(2)
        log.info("streaming incoming events, max %d concurrent game(s)",
                 self.cfg.max_concurrent_games)
        while True:
            try:
                for event in self.client.bots.stream_incoming_events():
                    self._handle_event(event)
            except KeyboardInterrupt:
                raise
            except Exception:
                log.exception("event stream dropped, reconnecting in 5s")
                time.sleep(5)

    def _handle_event(self, event: dict) -> None:
        kind = event.get("type")
        if kind == "challenge":
            challenge = event["challenge"]
            with self._lock:
                active = len(self.active)
            accept, reason = should_accept(challenge, self.cfg, active)
            challenger = (challenge.get("challenger") or {}).get("name", "?")
            if accept:
                log.info("accepting challenge %s from %s (%s, rated=%s)",
                         challenge["id"], challenger,
                         challenge.get("speed"), challenge.get("rated"))
                self.client.bots.accept_challenge(challenge["id"])
            else:
                log.info("declining challenge %s from %s: %s",
                         challenge["id"], challenger, reason)
                try:
                    self.client.bots.decline_challenge(challenge["id"],
                                                       reason=reason)
                except Exception:
                    self.client.bots.decline_challenge(challenge["id"])
        elif kind == "gameStart":
            game_id = event["game"]["id"]
            with self._lock:
                if game_id in self.active:
                    return
                thread = threading.Thread(target=self._play_game,
                                          args=(game_id,), daemon=True,
                                          name=f"game-{game_id}")
                self.active[game_id] = thread
            thread.start()
        elif kind == "gameFinish":
            log.info("game finished: %s", event.get("game", {}).get("id"))

    def _play_game(self, game_id: str) -> None:
        player = EnginePlayer(self.cfg)
        policy = GamePolicy(self.cfg)
        our_color: chess.Color | None = None
        try:
            player.start()
            for state in self.client.bots.stream_game_state(game_id):
                if state.get("type") == "gameFull":
                    white = (state.get("white") or {}).get("name", "")
                    our_color = chess.WHITE if white == self.username \
                        else chess.BLACK
                    log.info("game %s: we are %s, opponent %s", game_id,
                             "white" if our_color else "black",
                             (state.get("black") or {}).get("name")
                             if our_color else white)
                    game_state = state.get("state") or {}
                elif state.get("type") == "gameState":
                    game_state = state
                elif state.get("type") == "chatLine":
                    continue
                else:
                    continue

                status = game_state.get("status", "started")
                if status != "started":
                    log.info("game %s over: %s winner=%s", game_id, status,
                             game_state.get("winner"))
                    break
                if our_color is None:
                    continue

                board = chess.Board()
                for uci in (game_state.get("moves") or "").split():
                    board.push_uci(uci)

                # Opponent draw offer?
                opp_offer = game_state.get(
                    "bdraw" if our_color == chess.WHITE else "wdraw")
                if opp_offer:
                    accept = policy.accept_draw_offer()
                    log.info("game %s: draw offer, accept=%s (score=%s)",
                             game_id, accept, policy.last_score_cp)
                    self._draw(game_id, accept)
                    if accept:
                        continue

                if board.turn != our_color or board.is_game_over():
                    continue

                choice = player.choose_move(
                    board,
                    wtime_ms=game_state.get("wtime"),
                    btime_ms=game_state.get("btime"),
                    winc_ms=game_state.get("winc") or 0,
                    binc_ms=game_state.get("binc") or 0)
                log.info("game %s ply %d: %s score=%s%s", game_id,
                         board.ply(), choice.move.uci(), choice.score_cp,
                         " (book)" if choice.from_book else "")
                self.client.bots.make_move(game_id, choice.move.uci())

                board.push(choice.move)
                action = policy.note_our_score(choice.score_cp, board.ply())
                if action == "resign":
                    log.info("game %s: resigning, score %s for %d moves",
                             game_id, choice.score_cp, policy.bad_streak)
                    self.client.bots.resign_game(game_id)
                    break
                if action == "offer_draw":
                    self._draw(game_id, True)
                player.start_ponder(board, choice.ponder)
        except Exception:
            log.exception("game %s crashed", game_id)
        finally:
            player.stop()
            with self._lock:
                self.active.pop(game_id, None)


# --------------------------------------------------------------------------
# Self-test without a token: real UCI handshake + a few engine moves
# --------------------------------------------------------------------------

def selftest(cfg: Config) -> int:
    player = EnginePlayer(cfg)
    try:
        name = player.start()
        board = chess.Board()
        for i in range(6):
            choice = player.choose_move(board, wtime_ms=60000, btime_ms=60000,
                                        winc_ms=0, binc_ms=0)
            assert choice.move in board.legal_moves, choice.move
            print(f"ply {i}: {choice.move.uci()} score_cp={choice.score_cp} "
                  f"ponder={choice.ponder.uci() if choice.ponder else '-'}")
            board.push(choice.move)
            if choice.ponder and choice.ponder in board.legal_moves:
                player.start_ponder(board, choice.ponder)
                time.sleep(0.3)
                player.stop_ponder()
                print("ponder start/stop: ok")
        print(f"SELFTEST PASS engine={name}")
        return 0
    finally:
        player.stop()


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description="Berkelium Lichess bot")
    parser.add_argument("--selftest", action="store_true",
                        help="test the engine locally, no Lichess token needed")
    parser.add_argument("--check-config", action="store_true",
                        help="print effective config (token redacted) and exit")
    args = parser.parse_args(argv)
    logging.basicConfig(
        level=os.environ.get("LOG_LEVEL", "INFO").upper(),
        format="%(asctime)s %(levelname)s %(name)s %(message)s")
    cfg = Config.from_env()
    if args.check_config:
        shown = {k: ("<set>" if k == "token" and v else v)
                 for k, v in vars(cfg).items()}
        for k, v in shown.items():
            print(f"{k}={v}")
        return 0
    if args.selftest:
        return selftest(cfg)
    if not cfg.token:
        log.error("LICHESS_TOKEN is not set. Copy .env.example to .env and "
                  "put the BOT account token there (see README).")
        return 2
    LichessBot(cfg).run()
    return 0


if __name__ == "__main__":
    sys.exit(main())
