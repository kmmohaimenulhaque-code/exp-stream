#!/usr/bin/env python3
"""Unit tests that need no Lichess token. Run: python -m unittest -v"""
import os
import unittest
from unittest.mock import MagicMock, patch

import chess

import lichess_bot as bot


def challenge(**over):
    base = {
        "id": "abc123",
        "rated": True,
        "variant": {"key": "standard"},
        "speed": "blitz",
        "timeControl": {"type": "clock", "limit": 180, "increment": 2},
        "challenger": {"name": "someone"},
    }
    base.update(over)
    return base


class ChallengeRules(unittest.TestCase):
    def setUp(self):
        self.cfg = bot.Config()

    def test_accepts_standard_rated_blitz(self):
        self.assertEqual(bot.should_accept(challenge(), self.cfg), (True, ""))

    def test_accepts_casual_rapid(self):
        ok, _ = bot.should_accept(
            challenge(rated=False, speed="rapid",
                      timeControl={"type": "clock", "limit": 600,
                                   "increment": 0}), self.cfg)
        self.assertTrue(ok)

    def test_declines_variant(self):
        ok, reason = bot.should_accept(
            challenge(variant={"key": "chess960"}), self.cfg)
        self.assertFalse(ok)
        self.assertEqual(reason, "variant")

    def test_declines_ultrabullet_and_correspondence(self):
        self.assertFalse(bot.should_accept(
            challenge(speed="ultraBullet",
                      timeControl={"type": "clock", "limit": 15,
                                   "increment": 0}), self.cfg)[0])
        self.assertFalse(bot.should_accept(
            challenge(speed="correspondence",
                      timeControl={"type": "correspondence"}), self.cfg)[0])

    def test_declines_too_fast_clock(self):
        self.assertFalse(bot.should_accept(
            challenge(timeControl={"type": "clock", "limit": 30,
                                   "increment": 0}), self.cfg)[0])

    def test_declines_when_busy(self):
        ok, reason = bot.should_accept(challenge(), self.cfg, active_games=1)
        self.assertFalse(ok)
        self.assertEqual(reason, "later")

    def test_rated_switch(self):
        cfg = bot.Config(accept_rated=False)
        self.assertFalse(bot.should_accept(challenge(), cfg)[0])
        self.assertTrue(bot.should_accept(challenge(rated=False), cfg)[0])


class Policy(unittest.TestCase):
    def test_resign_after_streak(self):
        p = bot.GamePolicy(bot.Config())
        self.assertEqual(p.note_our_score(-1200, ply=30), "")
        self.assertEqual(p.note_our_score(-1500, ply=32), "")
        self.assertEqual(p.note_our_score(-2000, ply=34), "resign")

    def test_no_resign_early_or_on_recovery(self):
        p = bot.GamePolicy(bot.Config())
        for ply in (2, 4, 6):
            self.assertEqual(p.note_our_score(-2000, ply=ply), "")
        p2 = bot.GamePolicy(bot.Config())
        p2.note_our_score(-1200, ply=30)
        p2.note_our_score(-1200, ply=32)
        self.assertEqual(p2.note_our_score(-100, ply=34), "")
        self.assertEqual(p2.bad_streak, 0)

    def test_draw_acceptance(self):
        p = bot.GamePolicy(bot.Config())
        self.assertTrue(p.accept_draw_offer())          # book phase
        p.note_our_score(300, ply=40)
        self.assertFalse(p.accept_draw_offer())         # winning: play on
        p.note_our_score(-300, ply=42)
        self.assertTrue(p.accept_draw_offer())          # losing: take it

    def test_score_mapping(self):
        mate = chess.engine.PovScore(chess.engine.Mate(3), chess.WHITE)
        self.assertEqual(bot.score_to_cp(mate, chess.WHITE), 100000)
        self.assertEqual(bot.score_to_cp(mate, chess.BLACK), -100000)
        cp = chess.engine.PovScore(chess.engine.Cp(42), chess.BLACK)
        self.assertEqual(bot.score_to_cp(cp, chess.WHITE), -42)
        self.assertIsNone(bot.score_to_cp(None, chess.WHITE))


class ConfigAndEnv(unittest.TestCase):
    def test_dotenv_and_redaction(self):
        env = bot.BOT_DIR / ".env.test-tmp"
        env.write_text("LICHESS_TOKEN=secret-value\nENGINE_THREADS=2\n")
        try:
            with patch.dict(os.environ, {}, clear=True):
                bot.load_dotenv(env)
                self.assertEqual(os.environ["LICHESS_TOKEN"], "secret-value")
                self.assertEqual(os.environ["ENGINE_THREADS"], "2")
        finally:
            env.unlink()

    def test_limit_elo_clamped_in_engine_options(self):
        cfg = bot.Config(limit_elo=9999)
        fake = MagicMock()
        fake.options = {"Threads": 1, "Hash": 1, "Move Overhead": 1,
                        "Ponder": 1, "UCI_LimitStrength": 1, "UCI_Elo": 1}
        fake.id = {"name": "fake"}
        player = bot.EnginePlayer(cfg)
        with patch.object(bot.chess.engine.SimpleEngine, "popen_uci",
                          return_value=fake), \
             patch.object(bot.Path, "is_file", return_value=True):
            player.start()
        sent = fake.configure.call_args[0][0]
        self.assertEqual(sent["UCI_Elo"], 3190)
        self.assertTrue(sent["UCI_LimitStrength"])


class MockGameLoop(unittest.TestCase):
    """Drive _play_game with a fake berserk client and the real policy,
    engine replaced by a stub that plays the first legal move."""

    def test_game_loop_makes_legal_moves_and_stops(self):
        cfg = bot.Config()
        with patch.dict("sys.modules", {"berserk": MagicMock()}):
            lichess = bot.LichessBot.__new__(bot.LichessBot)
        lichess.cfg = cfg
        lichess.username = "BerkeliumBot"
        lichess.active = {}
        lichess._lock = bot.threading.Lock()
        lichess.client = MagicMock()

        states = [
            {"type": "gameFull",
             "white": {"name": "BerkeliumBot"}, "black": {"name": "opp"},
             "state": {"type": "gameState", "moves": "", "wtime": 60000,
                       "btime": 60000, "winc": 0, "binc": 0,
                       "status": "started"}},
            {"type": "gameState", "moves": "e2e4 e7e5", "wtime": 59000,
             "btime": 59000, "winc": 0, "binc": 0, "status": "started"},
            {"type": "gameState", "moves": "e2e4 e7e5 g1f3 b8c6",
             "wtime": 58000, "btime": 58000, "winc": 0, "binc": 0,
             "status": "resign", "winner": "white"},
        ]
        lichess.client.bots.stream_game_state.return_value = iter(states)

        class StubPlayer:
            def __init__(self, cfg): pass
            def start(self): return "stub"
            def stop(self): pass
            def start_ponder(self, board, move): pass
            def choose_move(self, board, **kw):
                for uci in ("e2e4", "g1f3"):
                    move = chess.Move.from_uci(uci)
                    if move in board.legal_moves:
                        return bot.MoveChoice(move, score_cp=25)
                return bot.MoveChoice(next(iter(board.legal_moves)),
                                      score_cp=25)

        with patch.object(bot, "EnginePlayer", StubPlayer):
            lichess._play_game("game1")
        made = [c.args[1] for c in
                lichess.client.bots.make_move.call_args_list]
        self.assertEqual(len(made), 2)
        board = chess.Board()
        for uci in made:
            self.assertIn(chess.Move.from_uci(uci), board.legal_moves)
            board.push_uci(uci)
            # opponent reply from the scripted states
            board.push_uci("e7e5" if uci == made[0] else "b8c6")


if __name__ == "__main__":
    unittest.main()
