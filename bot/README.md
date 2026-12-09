# Berkelium Chess on Lichess

UCI bridge that plays the Berkelium engine (Stockfish fork) on Lichess
through the Bot API. One game at a time by default, standard chess only,
pondering on, optional polyglot book and Syzygy tablebases.

**Bot account only.** Running an engine on a human Lichess account is
cheating and the account will be banned. The script refuses to play if the
account does not have the BOT title.

## One-time setup (you do this, ~5 minutes)

1. Create a **new, dedicated** Lichess account for the bot, e.g.
   `BerkeliumBot`, with its own email. Do not use your personal account.
   The account must not have played any games yet.
2. Create an API token for that account:
   Lichess → Preferences → API access tokens → New token.
   Give it the scopes **"Play games with the bot API"** (`bot:play`) and
   **"Read preferences"** is not needed. Name it e.g. `berkelium-bot`.
3. Upgrade the account to a BOT account. Either:
   - run once: `curl -X POST -H "Authorization: Bearer <token>" https://lichess.org/api/bot/account/upgrade`
   - This is **irreversible** and the account can then only play via the
     Bot API. That is exactly what we want.
4. Put the token in `bot/.env` (copy `.env.example` first):
   `LICHESS_TOKEN=<token>`. Never commit `.env`, never paste the token in
   chat. If it leaks, revoke it in Lichess preferences and make a new one.

## Install and run

```bash
cd berkelium-chess/bot
python3 -m venv .venv
.venv/bin/pip install -r requirements.txt
cp .env.example .env   # then edit .env and add the token

.venv/bin/python lichess_bot.py --check-config   # config, token redacted
.venv/bin/python lichess_bot.py --selftest       # engine test, no token
.venv/bin/python lichess_bot.py                  # go online
```

The engine binary defaults to `../engine/src/stockfish`; override with
`ENGINE_PATH` in `.env`. To keep the bot online 24/7 it needs a machine
that stays on (this workspace, a VPS, or similar); a Hugging Face Space is
for the playable web demo, not for holding the Lichess stream.

Then challenge the bot from any Lichess account, or let other bots/humans
challenge it. It accepts standard bullet/blitz/rapid/classical, rated and
casual, 1–60 minutes initial time, increment up to 60s, one game at a
time. Everything is tunable in `.env`.

## Behaviour

- Full strength by default (`UCI_LimitStrength` off). Set `LIMIT_ELO`
  (1320–3190) in `.env` to cap it.
- `ENGINE_THREADS`, `ENGINE_HASH_MB`, `MOVE_OVERHEAD_MS` (raise this if
  the bot ever flags: it is the network/processing safety margin),
  `PONDER=true` analyses the expected reply on the opponent's clock.
- `BOOK_PATH`: optional polyglot `.bin` opening book, weighted random
  choice for the first `BOOK_MAX_PLY` plies. Missing file = no book, no
  crash. `SYZYGY_PATH`: optional tablebase directory, passed to the
  engine as `SyzygyPath` when it exists.
- Resigns when the engine score is at or below `RESIGN_CP` (default
  −1000) for 3 of our moves in a row after ply 20. Accepts draw offers
  when not winning (`DRAW_ACCEPT_CP`, default +50). Draw offers from us
  are off by default.
- Logs to stdout with timestamps: challenges, moves, scores, results.
  `LOG_LEVEL=DEBUG` for more.

## Tests

```bash
cd berkelium-chess/bot
.venv/bin/python -m unittest -v        # rules, policy, mock game loop
.venv/bin/python lichess_bot.py --selftest   # real engine UCI + moves
```

## Licence note

The engine is a Stockfish derivative (GPLv3). If you distribute the bot
with the engine binary, ship the corresponding engine source too, and keep
the Stockfish credit in the UCI identity.
