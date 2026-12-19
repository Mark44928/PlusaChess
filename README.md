# PlusaChess

[![CI](https://github.com/Mark44928/PlusaChess/actions/workflows/ci.yml/badge.svg)](https://github.com/Mark44928/PlusaChess/actions/workflows/ci.yml)
[![Pages](https://github.com/Mark44928/PlusaChess/actions/workflows/pages.yml/badge.svg)](https://github.com/Mark44928/PlusaChess/actions/workflows/pages.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

A cool-looking terminal chess game built with C++17, FTXUI, and — as your
opponent — Stockfish.

![Board](docs/screenshot.txt)

<!-- screenshots -->

## Screenshots

## Features

- **Play on Person** — two humans alternate on the same terminal; `v` (or
  Settings via `s` at the menu) flips the board so each player sees their
  own pieces at the bottom
- **Play a bot** — eight named opponents picked at the mode menu with [d]: Fib
  (0 Elo, random), Jake (100), Kram (200), Gux (500), Rokid (1000), Mastas
  (1500), Hetras (2000) and Nox (Stockfish at maximum strength). Elo numbers
  are targets on Stockfish's own scale; play either colour. The seven engine
  bots are Stockfish configurations over UCI — Skill Level, UCI_Elo, depth
  caps and move time — through the real engine binary fetched with one
  command (`make engine`) or any `stockfish` on `$PATH` /
  `$PLUSACHESS_STOCKFISH`. Fib plays pure random legal moves and needs no
  engine at all. Rules come from the vendored perft-verified
  [chess-library](https://github.com/Disservin/chess-library) (MIT).
  Play on Person works without any engine.
- **Bot chat** — Chess.com-style: the bots talk through the game — intro at
  start, reactions to your moves, comments on their own, end lines on
  checkmate and draws — each line shown as `<Bot>: "..."` under the footer.
  Weak bots are chatty (Fib speaks ~80% of turns); Nox mostly says "...".
  Play on Person, online AI and analysis are unaffected.
- **Hint** (`H`) — ask Stockfish for its preferred move in the current
  position; the suggested SAN move appears in the status line (full-strength
  search, independent of the chosen bot)
- **vs online AI** — mode `[3]` lets a free LLM play Black through the
  keyless [Kilo gateway](https://kilo.ai/docs/gateway): pick any free model,
  no signup, no API key. Needs `curl` (200 requests/h anonymous cap). Model
  replies are untrusted prose — every move is re-validated against the
  legal-move list before it touches the board. The model's own words show
  in the status line after each move.
- **Blindfold** — mode `[4]` plays the chosen bot with the board hidden: type
  your moves, read the announcements, keep the position in your head. The
  move list stays visible — the training-wheels level of blindfold chess.
- **Game analysis** (`A`) — a Chess.com-style review computed by the bundled
  Stockfish: per-move verdicts (★ Best, ! Excellent, ✓ Good, ?! Inaccuracy,
  ? Mistake, ?? Blunder), accuracy % and ACPL per player, phase splits, an
  eval glyph strip, a board preview that follows the move selection,
  "best was …" hints on the bad moves, and a one-line **engine summary**
  (worst blunder + accuracy comparison) computed from the analysis — no
  network needed.
- Bold Unicode chess pieces on a colored board with file/rank coordinates
- Two ways to move: **arrows + Enter** — the easy way, no typing — or
  typed algebraic (`e2e4`)
- Legal-move highlighting for the selected piece (dots for quiet moves,
  magenta for captures), last-move and king-in-check highlighting
- Move list panel in standard algebraic notation (SAN), updated live
- **Undo / redo** with full game history
- **FEN import/export** (`l` loads a position, `F` shows the full six-field FEN)
- **PGN export** (`p` shows a standards-formatted PGN with headers and result)
- **Clean copying** — the PGN/FEN overlays carry no border, so terminal
  selection copies plain text; `c` copies directly (clipboard on Termux with
  termux-api, otherwise `~/.cache/plusachess/last.pgn`). The overlay closes at
  once and a spinner shows "Copying PGN to clipboard..." while the clipboard
  tool wakes up — the UI stays responsive, and the result lands in the status
  line (or the GAME OVER banner) as `copied to clipboard` / `saved: ~/...`
- Check, checkmate, stalemate detection; game-over screen with rematch, menu,
  undo, PGN/FEN, analyse and quit
- Castling, en passant, and pawn promotion with piece choice (underpromotion)
- Draws: insufficient material, threefold repetition, fifty-move rule (declared automatically)
- In-app help overlay (`?` or `F1`)

## Build

```sh
make        # build the binary
make engine # fetch Stockfish (optional; the bot-mode opponent)
make run    # build and run
make check  # run smoke tests + syntax check
```

Requires a C++17 compiler (clang ≥ 5, GCC ≥ 7) and pthread. FTXUI and the
chess rules library are vendored in `third_party/` as an amalgamated source +
a single header — no external dependencies. `make engine` and the online-AI
mode (via `curl`) are the only network steps; everything else builds and
plays offline.

## Install

```sh
./install.sh                 # build and install to $PREFIX (or ~/.local)
./install.sh --prefix DIR    # install elsewhere
./install.sh --uninstall     # remove a recorded install
```

`install.sh` also copies a fetched engine (`make engine`) to
`<prefix>/lib/plusachess/stockfish` when present, and uninstall removes it
again. Any `stockfish` on your `PATH` or `$PLUSACHESS_STOCKFISH` takes
precedence — see [Rules & Engine](#rules--engine).

## Usage

```sh
./plusachess
```

On launch, pick a mode:

- `[1]` Play on Person
- `[2]` Play a Bot (you play White by default — change side in Settings)
- `[3]` Play with online AI (pick a free Kilo model)
- `[4]` Blindfold (board hidden — type your moves; same bots)
- `[d]` Bots — pick the opponent: Fib 0 Elo .. Nox max
- `[s]` Settings (board theme with color previews, flip, side)
- `[q]` Quit

A random tip shows under the menu; `?` opens help from there too. The menu
always shows the `[s] Settings` line, and the chosen settings persist across
sessions in `~/.config/plusachess/` (`theme.txt`, `bot.txt`, `side.txt`).

Settings keys (open with `s` at the menu):

| Key | Action |
|-----|--------|
| `t` | Cycle board theme (previews shown per row) |
| `v` | Toggle flip (Play on Person) |
| `c` | Toggle playing White or Black vs the bot / Blindfold |
| `Esc` | Close (any other key also closes) |

### Controls

| Key | Action |
|-----|--------|
| `←` `→` `↑` `↓` | Move the cursor (white block) |
| `Enter` | Select a piece / move to a marked square, or submit a typed move |
| `a`–`h`, `1`–`8` | Type a move (e.g. `e2e4`) |
| `q` `r` `b` `n` | Promotion choice (prompted when a pawn reaches the last rank) |
| `Backspace` | Delete last character |
| `Esc` | Clear input / cancel selection |
| `u` / `U` | Undo / redo |
| `l` | Load a FEN position |
| `p` / `F` | Show PGN / FEN (`c` copies & closes; selection stays clean — no border) |
| `A` (or `a` on game over) | Analyse the game (Stockfish review) |
| `H` | Hint: Stockfish's suggested move for this position (SAN in the status line) |
| `j` / `k`, `PgUp` / `PgDn` | Browse the analysis / model-picker lists |
| `m` | Back to the mode menu (on game over) |
| `?` or `F1` | Help overlay |
| `r` | Restart game |
| `s` | Resign (in game); at the menu it opens Settings (theme, flip, bot, side) |
| `v` | Flip the board (Play on Person) |
| `t` | Cycle board theme (Blue / Green / Purple / Wood / Ocean / Slate / Night) |
| `q` | Quit (asks first if a game with moves is in progress) |

## How to play

**Cursor mode (the easy way):** arrow keys move the cursor (white block).
Press `Enter` on one of your pieces to select it — legal destinations light
up (`•` for quiet moves, magenta for captures) — then move the cursor to a
destination and press `Enter`. No typing needed.

**Typed mode:** type the origin and destination squares in algebraic notation
and press Enter:

```
e2e4    — pawn from e2 to e4
g1f3    — knight from g1 to f3
e1g1    — castle king-side (O-O)
```

The board highlights:
- **Yellow** — currently selected square
- **Cyan `•`** — legal destination for the selected piece
- **Capture tint** (theme color) — capture available for the selected piece
- **Last-move tint** (theme color) — last move origin/destination
- **Red king** — king is in check
- **Underline** — cursor position

### FEN and PGN

- `F` shows the full six-field FEN of the current position (board, side to
  move, castling, en passant, halfmove clock, fullmove number).
- `l` loads a position from a typed or pasted FEN (4–6 fields; invalid input
  is rejected without touching the game).
- `p` shows the game as PGN with `[Event]`/`[White]`/`[Black]`/`[Result]`
  headers and SAN movetext. These two overlays render unbordered, so terminal
  selection copies plain text. Press `c` to copy directly: clipboard on
  Termux with termux-api, otherwise a file under `~/.cache/plusachess/`
  (`last.pgn` / `last.fen`). Copying is non-blocking: the overlay closes at
  once, a spinner shows "Copying ... to clipboard..." (Termux:API can take a
  few seconds to wake), and the result shows as `copied to clipboard` or
  `saved: ~/.cache/plusachess/last.pgn` in the status line - on the
  game-over screen, in the GAME OVER banner. On game over the footer lists
  every key that still works: `[r]ematch [m]enu [u]ndo [p]PGN [F]FEN
  [A]nalyse [q]uit`.

## Rules & Engine

**Rules** are the vendored [chess-library](https://github.com/Disservin/chess-library)
(`third_party/chess.hpp`, MIT, single header, perft-verified — the library
used while building Stockfish's winrate model). The old hand-rolled minimax
engine is gone: no move generation, evaluation, or draw logic is home-grown
anymore. The test suite pins perft(3) = 8902 through the adapter, so the
rules are tested, not trusted.

**The opponent** is a real Stockfish, spoken to over UCI as a separate
process (`src/uci.h`), configured per bot in Settings (`src/bots.h`):

| Bot | Elo target | How it plays |
|-----|-----------|--------------|
| Fib | 0 | pure random legal moves — no engine needed |
| Jake | 100 | Skill 0, depth 1, blunders ~half the moves |
| Kram | 200 | Skill 0, depth 1, blunders often |
| Gux | 500 | Skill 0, depth 2, occasional blunders |
| Rokid | 1000 | Skill 1, depth 4, short think |
| Mastas | 1500 | `UCI_LimitStrength` + `UCI_Elo 1500` |
| Hetras | 2000 | `UCI_LimitStrength` + `UCI_Elo 2000` |
| Nox | maximum | Skill 20, full strength, 4 threads, 3 s/move |

Elo numbers are targets on Stockfish's own scale (UCI_Elo is calibrated
1320–3190; below that the bots lean on Skill Level, shallow depth, short
move time and deliberate blunders) — treat the ladder as steps, not ratings.
Choosing Black in Settings makes the engine move first and flips the board so
your pieces sit at the bottom; the PGN tags switch to
`[White "Human"]` / `[Black "<bot name>"]`.
Engine output is untrusted: every `bestmove` is re-validated against the
legal-move list before it touches the board, so a misbehaving engine cannot
play an illegal move. If the engine is missing, fails to start, or dies
mid-game, the game pauses with a status hint instead of inventing a move —
Play on Person, Fib and every rules feature never need it.

**Hints** (key `H`, uppercase — lowercase `h` stays the h-file in typed moves)
ask the engine for its preferred move in the current position and print the
SAN suggestion in the status line. The hint always searches at full strength
(Skill Level 20, LimitStrength off, 800 ms) and then restores the chosen bot.

### Getting Stockfish

```sh
make engine    # downloads the official, unmodified Stockfish 19 build for
               # this machine into engines/<platform>/ (sha256-pinned)
```

Or put any UCI engine on your `PATH` as `stockfish`, or point
`$PLUSACHESS_STOCKFISH` at one. `./install.sh` copies the bundled engine to
`<prefix>/lib/plusachess/` when it is present.

### Playing the online AI

Mode `[3]` fetches the Kilo gateway's free-model catalog (`GET /models`, no
auth), lets you pick one with the arrow keys, then plays Black with
single-move chat completions. Keyless by design: no `Authorization` header is
ever sent (the gateway 401s an unverifiable bearer), and only models the
gateway marks free (`:free` suffix or `isFree` flag) are listed.

- Needs `curl` on `$PATH` (or `$PLUSACHESS_CURL`); Pass & Play and the rules
  never touch the network.
- Slow calls run on worker threads — the status line shows
  "`<model>` is thinking..." or "Fetching free models..." instead of the
  screen freezing.
- DNS/connect hiccups are retried once; if the catalog still cannot be
  fetched, the picker falls back to the last good list (cached under
  `~/.cache/plusachess/free-models.txt` and labeled "cached list - offline").
- Anonymous cap: 200 requests/h per IP; a full game is typically 30–80.
- Free models may log prompts upstream (the gateway marks
  `mayTrainOnYourPrompts`) — chess positions, nothing more, but know it.
- Replies follow an MCP-style structured contract: the model calls a
  `make_move` tool (`{"move": "e7e5"}`), with `{"move": ...}` JSON content
  and plain UCI text as fallbacks — `tool_choice` is "auto", so models that
  reject forced choices still work. Whatever comes back is re-validated
  against the legal-move list; one corrective retry, then the game pauses
  with a status hint. The model id lands in the PGN's Black tag.
- Reasoning models work: the completion budget is 8,000 tokens (about 8K,
  under the 8192 cap of the smallest free model) and the curl read runs up
  to 90 s, because free reasoners count thinking tokens against
  `max_tokens` (at 600 they hit `finish_reason: length` with no tool call
  every turn). A reply truncated while thinking reports "reply hit the
  token limit while reasoning - try a non-reasoning model".

### Game analysis (key `A`)

Press `A` on a finished game (any mode) or mid-game in Pass & Play. The
bundled Stockfish searches the positions around every ply (depth 10, 1.2 s
cap each — a full-game review takes roughly half a minute on a phone) and
grades the game Chess.com-style:

- **Verdicts** per move: ★ Best, ! Excellent, ✓ Good, ?! Inaccuracy,
  ? Mistake, ?? Blunder — the engine's top move is never judged down.
- **Accuracy % and ACPL** per player, opening/middlegame/endgame accuracy
  splits, and an eval glyph strip (`▁▂▃▄▅▆▇█`) of the whole game.
- **"best …" hints** on every Inaccuracy-or-worse move.
- **Board preview** beside the move list: the position after the selected
  move. Arrows/j/k move the selection and the board follows.

The formulas are the published ones: lichess's win% logistic and accuracy
curve, chess.com Classification V2 expected-points bands, and lila's mate
rules (mate created/lost graded on your own eval; a reshaped mate is not
flagged). Brilliant/Great/Book are rating-dependent or unpublished — they
are deliberately left out. Scroll with arrows/j/k/PgUp/PgDn (the board
preview follows the selection); `Esc` closes.

### Engine licensing

Stockfish is **GPLv3**; PlusaChess is MIT. The engine is never linked,
vendored, or modified: `make engine` fetches the **unmodified official
release binary** (sha256 pinned in `scripts/fetch-engine.sh`) and the game
spawns it as a separate process over a plain-text protocol, which keeps the
two works independent. Source for the fetched binary:
[official-stockfish/Stockfish @ sf_19](https://github.com/official-stockfish/Stockfish/tree/sf_19),
GPLv3 — [https://www.gnu.org/licenses/gpl-3.0.html](https://www.gnu.org/licenses/gpl-3.0.html).

## More from Mark44928

Built by [Mark44928](https://github.com/Mark44928) — dependency-free Termux + Linux tools, games, calculators, themes and offline-first web PWAs.

- [GitHub profile](https://github.com/Mark44928)
- [Project hub](https://mark44928.github.io/Mark44928/)
- [TuxMorph](https://github.com/Mark44928/TuxMorph) · [SnakTUI](https://github.com/Mark44928/SnakTUI) · [Pythonator](https://github.com/Mark44928/Pythonator)

## License

MIT — see [LICENSE](LICENSE).