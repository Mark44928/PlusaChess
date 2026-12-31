# PlusaChess

[![CI](https://github.com/Mark44928/PlusaChess/actions/workflows/ci.yml/badge.svg)](https://github.com/Mark44928/PlusaChess/actions/workflows/ci.yml)
[![Pages](https://github.com/Mark44928/PlusaChess/actions/workflows/pages.yml/badge.svg)](https://github.com/Mark44928/PlusaChess/actions/workflows/pages.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

A terminal chess game in C++17 with an FTXUI interface, where the opponent is
Stockfish.

![PlusaChess (terminal)](docs/screenshot-term.png)

![Board](docs/screenshot.txt)

<!-- screenshots -->

## Web version

A full browser version lives at the repo root ([`index.html`](index.html)) and
is live at https://mark44928.github.io/PlusaChess/. It has Pass & Play, all 21
bots with their chat and gambit books, Blindfold, Battle mode, 64 puzzles,
18 guided **Learn** challenges, live **Coach** feedback with five switchable
coach personas plus Hint/Threat helpers, chess clocks, opening recognition,
hints, Stockfish analysis, PGN/FEN import/export, themes, and the restored
**Kilo AI** mode
(keyless free models from `ai-gateway.kilo.ai`: pick a free model and play
against an LLM). Auto-analysis evaluates each position live in the eval bar
and runs the full Game Review automatically when a game ends (toggle it in
Settings). Chess clocks with 10 presets (Off, 1+0 Bullet, 3+0/3+2/5+0/5+3
Blitz, 10+0/10+5/15+10 Rapid, 30+0 Classical) show on both player bars,
increment after each move, flag on timeout, and persist in settings. The
current opening name is recognised from a shared table and shown in the pill
bar as you play. Click any move in the list — or use Home/End and
PageUp/PageDown — to preview that position read-only while the game clock keeps
running (Live/End returns to the board), and reviewed moves show their verdict
glyph inline. Move sounds cover quiet moves, captures, castling, promotion,
check and game end. Stockfish runs locally as a Web Worker (vendored
`vendor/stockfish.js` + `vendor/stockfish.wasm`).

The Chess.com-style Part 2 pass adds a **Report Card** to Game Review
(per-player rating plus Opening, Tactics, Strategy and Endgame scores with
takeaways), a **Board Editor** for setting up any position on a 8x8 grid
with a piece palette, side-to-move and castling toggles, FEN load and
"Load position", and **Puzzle Points** (tiers Wood through Legend, solve
streaks and a progress pill in puzzle mode; saved in localStorage).

Start it locally with:

```sh
make web        # serves http://localhost:8080/ (pick another port: make web WEB_PORT=9000)
```

or directly:

```sh
python3 -m http.server 8080 --bind 127.0.0.1
```

## Screenshots

## Features

- **Home screen**: a Chess.com-style grouped menu (PLAY, TRAIN, OPTIONS).
  Move the highlight with Up/Down or j/k and press Enter, or use the number
  and letter hotkeys (`1`-`6`, `d`, `s`, `C`, `?`, `q`).
- **Player bars**: each side shows its name, active-turn dot, material lead,
  clock and captured opponent pieces (derived from the game's starting
  inventory), wrapped around the board.
- **Play on Person**: two humans take turns on the same terminal. `v` (or
  Settings, via `s` at the menu) flips the board so each player sees their own
  pieces at the bottom.
- **Play a bot**: pick one of 21 named opponents at the mode menu with `[d]`.
  The ladder runs from Fib (0 Elo, always blunders) through Jake (100), Kram
  (200), Gux (500), Rokid (1000), Mastas (1500) and Hetras (2000) up to Nox
  (Stockfish at maximum strength). Elo numbers are targets on Stockfish's own
  scale, and you can play either colour. The engine bots are Stockfish
  configurations over UCI: Skill Level, UCI_Elo, depth caps and move time,
  driven through the real engine binary fetched with one command
  (`make engine`) or any `stockfish` on `$PATH` / `$PLUSACHESS_STOCKFISH`. Fib
  always picks the worst-scoring legal move and needs no engine at all. The
  streamer clones play their real signatures (Anny 1.d4/c4, Ritty's Alien
  Gambit vs the Caro-Kann, Mevy's Queen's Gambit, Rosy's London/Stafford,
  Hiku's Bongcloud) and otherwise use their real rating-level Stockfish.
  Rules come from the vendored perft-verified
  [chess-library](https://github.com/Disservin/chess-library) (MIT). Play on
  Person works without any engine.
- **Bot chat**: Chess.com-style. The bots talk through the game (intro at
  start, reactions to your moves, comments on their own, end lines on
  checkmate and draws), each line shown as `<Bot>: "..."` under the footer.
  Weak bots are chatty (Fib speaks on ~80% of turns), while Nox mostly says
  "...". Play on Person and analysis are unaffected.
- **Hint** (`H`): ask Stockfish for its preferred move in the current
  position and read the suggested SAN move in the status line. The search
  runs at full strength, independent of the chosen bot.
- **Blindfold**: mode `[3]` plays the chosen bot with the board hidden. Type
  your moves, read the announcements, keep the position in your head. The
  move list stays visible, which makes this the training-wheels level of
  blindfold chess.
- **Battle**: mode `[4]` picks two opponents (bot or Stockfish) and watches
  them play each other. The same opponent on both sides is allowed.
- **Puzzles**: mode `[5]` offers 64 puzzles. Numbers 1-50 are checkmates in
  1-3, and 51-64 are tactics and endgames (forks, pins, skewers,
  discovered/double check, hanging pieces, promotion and pawn endgames). Find
  the winning moves; wrong moves are rejected, forced replies play
  automatically, and solved puzzles are ticked and saved. `n` next, `p`
  picker, `r` retry, `m` menu.
- **Learn**: mode `[6]` offers 18 guided challenges across three tracks
  (Basics, Tactics, Endgames). Each has a goal, a start position, a legal
  solution line, three progressive hints and an explanation on solve. Wrong
  moves are rejected, forced replies play automatically, and solved
  challenges are saved. `H` hint, `n` next, `p` picker, `r` retry, `m` menu.
  The web version mirrors the same challenge data with the same three-track
  progress.
- **Coach** (`C`): live Stockfish feedback on the moves you play in Play on
  Person and vs Bot games. Each move is graded Best, Excellent, Good,
  Inaccuracy, Mistake or Blunder against the engine's top move, with a short
  tip and the best alternative when you missed it. The setting persists; in
  the web version toggle **Play with Coach** in the Coach panel or press `C`.
  Five coach personas (`src/coaches.h`, mirrored as `COACHES` in `data.js`)
  each have their own avatar, accent colour and voice for every verdict:
  Coach Nora (Patient Teacher), Coach Blaze (Hype Trainer), Professor Owl
  (Positional Sage), Rook (Street Coach) and Nibbles (Chaotic Oracle). Click
  the coach avatar in the panel (or pick one in Settings → Coach persona; TUI
  Settings `[k]`) to switch. **Hint** gives a persona nudge and reveals the
  move on a second press; **Threat** highlights the move your opponent is
  eyeing as a red arrow. `coachpersona.txt` remembers the TUI pick.
- **Game analysis** (`A`): a Chess.com-style review computed by the bundled
  Stockfish. Per-move verdicts (★ Best, ! Excellent, ✓ Good, ?! Inaccuracy,
  ? Mistake, ?? Blunder), accuracy % and ACPL per player, phase splits, an
  eval glyph strip, a board preview that follows the move selection, "best
  was …" hints on the bad moves, a one-line **engine summary** (worst
  blunder plus accuracy comparison) computed from the analysis, and a
  **Report Card** (rating label plus Opening, Tactics, Strategy and Endgame
  scores with takeaway lines). No network needed.
- Bold Unicode chess pieces on a colored board with file/rank coordinates.
- Two ways to move: **arrows + Enter** (the easy way, no typing) or typed
  algebraic (`e2e4`).
- Legal-move highlighting for the selected piece (dots for quiet moves,
  magenta for captures), plus last-move and king-in-check highlighting.
- Move list panel in standard algebraic notation (SAN), updated live.
- **Undo / redo** with full game history.
- **FEN import/export**: `l` loads a position, `F` shows the full six-field
  FEN.
- **PGN export**: `p` shows a standards-formatted PGN with headers, an optional
  `[Opening "..."]` tag when the line is recognised, and the result.
- **Opening recognition**: the status/info line above the footer names the
  opening from the shared SAN table (`src/openings.h`, mirrored in `data.js`)
  and the same name is written to the PGN.
- **Chess clock**: Settings `[o]` cycles Off, 1+0, 3+0, 3+2, 5+0, 5+3,
  10+0 (default), 10+5, 15+10, 30+0 for Play on Person and vs Bot games. The
  current White/Black times show under the board, increment after each move,
  pause while menus/overlays are open, and flag the side to move on timeout
  ("Wins on time"). The preset persists in `time.txt`.
- **Clean copying**: the PGN/FEN overlays carry no border, so terminal
  selection copies plain text — the same principle as the web move-list
  history preview.
  selection copies plain text. `c` copies directly (clipboard on Termux with
  termux-api, otherwise `~/.cache/plusachess/last.pgn`). The overlay closes at
  once and a spinner shows "Copying PGN to clipboard..." while the clipboard
  tool wakes up, so the UI stays responsive. The result lands in the status
  line (or the GAME OVER banner) as `copied to clipboard` or `saved: ~/...`.
- Check, checkmate, and stalemate detection, with a game-over screen offering
  rematch, menu, undo, PGN/FEN, analyse and quit.
- Castling, en passant, and pawn promotion with piece choice
  (underpromotion).
- Draws: insufficient material, threefold repetition, fifty-move rule
  (declared automatically).
- In-app help overlay (`?` or `F1`).

## Build

```sh
make        # build the binary
make engine # fetch Stockfish (optional; the bot-mode opponent)
make run    # build and run
make check  # run smoke tests + syntax check
```

Requires a C++17 compiler (clang ≥ 5, GCC ≥ 7) and pthread. FTXUI and the
chess rules library are vendored in `third_party/` as an amalgamated source
plus a single header, so there are no external dependencies. `make engine` and
the online-AI mode (via `curl`) are the only network steps; everything else
builds and plays offline.

## Install

```sh
./install.sh                 # build and install to $PREFIX (or ~/.local)
./install.sh --prefix DIR    # install elsewhere
./install.sh --uninstall     # remove a recorded install
```

`install.sh` also copies a fetched engine (`make engine`) to
`<prefix>/lib/plusachess/stockfish` when present, and uninstall removes it
again. Any `stockfish` on your `PATH` or `$PLUSACHESS_STOCKFISH` takes
precedence. See [Rules & Engine](#rules--engine).

## Usage

```sh
./plusachess
```

On launch, a grouped home screen lists the modes (Up/Down or j/k + Enter, or
the hotkeys):

- `[1]` Play on Person
- `[2]` Play a Bot (you play White by default; change side in Settings)
- `[3]` Blindfold (board hidden, type your moves; same bots)
- `[4]` Battle: pick two opponents (bot or Stockfish) and watch them play; the same opponent on both sides is allowed
- `[5]` Puzzles: 64 puzzles, mates plus tactics and endgames (forks, pins, skewers, promotion); progress saved
- `[6]` Learn: 18 guided challenges across Basics, Tactics and Endgames; progress saved
- `[d]` Bots: pick the opponent, Fib 0 Elo up to Nox at max
- `[s]` Settings (board theme with color previews, flip, side, coach)
- `[q]` Quit

A random tip shows under the menu, and `?` opens help from there too. The
menu always shows the `[s] Settings` line, and the chosen settings persist
across sessions in `~/.config/plusachess/` (`theme.txt`, `bot.txt`,
`side.txt`).

Settings keys (open with `s` at the menu):

| Key | Action |
|-----|--------|
| `t` | Cycle board theme (previews shown per row) |
| `v` | Toggle flip (Play on Person) |
| `c` | Toggle playing White or Black vs the bot / Blindfold |
| `C` | Toggle live Coach feedback (also `C` in game) |
| `k` | Cycle coach persona (Nora, Blaze, Professor Owl, Rook, Nibbles) |
| `o` | Cycle chess clock preset (Off, 1+0 ... 30+0) |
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
| `p` / `F` | Show PGN / FEN (`c` copies & closes; selection stays clean, no border) |
| `A` (or `a` on game over) | Analyse the game (Stockfish review) |
| `H` | Hint: Stockfish's suggested move; in Learn, reveals the next progressive hint |
| `C` | Toggle Coach: live Stockfish verdict after each of your moves |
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
Press `Enter` on one of your pieces to select it; legal destinations light up
(`•` for quiet moves, magenta for captures). Move the cursor to a destination
and press `Enter`. No typing needed.

**Typed mode:** type the origin and destination squares in algebraic notation
and press Enter:

```
e2e4    pawn from e2 to e4
g1f3    knight from g1 to f3
e1g1    castle king-side (O-O)
```

The board highlights:

- **Yellow**: the currently selected square
- **Cyan `•`**: a legal destination for the selected piece
- **Capture tint** (theme color): a capture available to the selected piece
- **Last-move tint** (theme color): the last move's origin and destination
- **Red king**: the king is in check
- **Underline**: the cursor position

### FEN and PGN

- `F` shows the full six-field FEN of the current position (board, side to
  move, castling, en passant, halfmove clock, fullmove number).
- `l` loads a position from a typed or pasted FEN (4 to 6 fields; invalid
  input is rejected without touching the game).
- `p` shows the game as PGN with `[Event]`/`[White]`/`[Black]`/`[Result]`
  headers and SAN movetext. Both overlays render unbordered, so terminal
  selection copies plain text. Press `c` to copy directly: clipboard on Termux
  with termux-api, otherwise a file under `~/.cache/plusachess/`
  (`last.pgn` / `last.fen`). Copying is non-blocking, since the overlay closes
  at once and a spinner shows "Copying ... to clipboard..." while Termux:API
  wakes up. The result shows as `copied to clipboard` or
  `saved: ~/.cache/plusachess/last.pgn` in the status line, or in the GAME
  OVER banner when the status line is hidden. On game over the footer lists
  every key that still works: `[r]ematch [m]enu [u]ndo [p]PGN [F]FEN
  [A]nalyse [q]uit`.

## Rules & Engine

**Rules** come from the vendored
[chess-library](https://github.com/Disservin/chess-library)
(`third_party/chess.hpp`, MIT, single header, perft-verified, the library used
while building Stockfish's winrate model). The old hand-rolled minimax engine
is gone, so no move generation, evaluation or draw logic is home-grown
anymore. The test suite pins perft(3) = 8902 through the adapter, so the rules
are tested rather than trusted.

**The opponent** is a real Stockfish, spoken to over UCI as a separate process
(`src/uci.h`), configured per bot in the roster (`src/bots.h`):

| Bot | Elo target | How it plays |
|-----|-----------|--------------|
| Fib | 0 | always blunders (worst legal move), no engine needed |
| Jake | 100 | Skill 0, depth 1, blunders ~80% of the time |
| Kram | 200 | Skill 0, depth 1, blunders often |
| Gux | 500 | Skill 0, depth 2, occasional blunders |
| Rokid | 1000 | Skill 1, depth 3, rare blunders |
| Mastas | 1500 | `UCI_LimitStrength` + `UCI_Elo 1500` |
| Hetras | 2000 | `UCI_LimitStrength` + `UCI_Elo 2000` |
| Nox | maximum | Skill 20, full strength, 4 threads, 3 s/move |

The table covers the main rungs of the ladder; the roster holds 21 opponents
in total, including streamer clones at their real ratings (Anny 2150, Pyx
2300, Mevy 2400, Rosy 2423, Sable 2500, Ritty 2530, Tarn 2700, Hiku 2792,
Magey 2882, Vale 2900, Rune 3100) with no artificial random blunders — their
signature openings are the personality, not lowered strength. Elo numbers are
targets on Stockfish's own scale (UCI_Elo is calibrated 1320-3190, and below
that the bots lean on Skill Level, shallow depth, short move time and
deliberate blunders), so treat the ladder as steps, not ratings.

Choosing Black in Settings makes the engine move first and flips the board so
your pieces sit at the bottom; the PGN tags switch to
`[White "Human"]` / `[Black "<bot name>"]`. Engine output is untrusted: every
`bestmove` is re-validated against the legal-move list before it touches the
board, so a misbehaving engine cannot play an illegal move. If the engine is
missing, fails to start, or dies mid-game, the game pauses with a status hint
instead of inventing a move. Play on Person, Fib and every rules feature never
need it.

**Hints** (key `H`, uppercase, because lowercase `h` stays the h-file in typed
moves) ask the engine for its preferred move in the current position and print
the SAN suggestion in the status line. The hint always searches at full
strength (Skill Level 20, LimitStrength off, 800 ms) and then restores the
chosen bot.

### Getting Stockfish

```sh
make engine    # downloads the official, unmodified Stockfish 19 build for
               # this machine into engines/<platform>/ (sha256-pinned)
```

Or put any UCI engine on your `PATH` as `stockfish`, or point
`$PLUSACHESS_STOCKFISH` at one. `./install.sh` copies the bundled engine to
`<prefix>/lib/plusachess/` when it is present.

### Game analysis (key `A`)

Press `A` on a finished game (any mode) or mid-game in Pass & Play. The
bundled Stockfish searches the positions around every ply (depth 10, 1.2 s cap
each, so a full-game review takes roughly half a minute on a phone) and grades
the game Chess.com-style:

- **Verdicts** per move: ★ Best, ! Excellent, ✓ Good, ?! Inaccuracy,
  ? Mistake, ?? Blunder. The engine's top move is never judged down.
- **Accuracy % and ACPL** per player, opening/middlegame/endgame accuracy
  splits, and an eval glyph strip (`▁▂▃▄▅▆▇█`) of the whole game.
- **"best …" hints** on every Inaccuracy-or-worse move.
- **Board preview** beside the move list, showing the position after the
  selected move. Arrows and j/k move the selection and the board follows.

The formulas are the published ones: lichess's win% logistic and accuracy
curve, chess.com Classification V2 expected-points bands, and lila's mate
rules (mate created or lost is graded on your own eval, and a reshaped mate is
not flagged). Brilliant/Great/Book are rating-dependent or unpublished, so
they are deliberately left out. Scroll with arrows/j/k/PgUp/PgDn; `Esc`
closes.

### Engine licensing

Stockfish is **GPLv3**; PlusaChess is MIT. The engine is never linked,
vendored or modified: `make engine` fetches the **unmodified official release
binary** (sha256 pinned in `scripts/fetch-engine.sh`) and the game spawns it
as a separate process over a plain-text protocol, which keeps the two works
independent. Source for the fetched binary:
[official-stockfish/Stockfish @ sf_19](https://github.com/official-stockfish/Stockfish/tree/sf_19),
GPLv3: [https://www.gnu.org/licenses/gpl-3.0.html](https://www.gnu.org/licenses/gpl-3.0.html).

## More from Mark44928

Built by [Mark44928](https://github.com/Mark44928), mostly small tools for
Termux and Linux: games, calculators, themes and offline-first web PWAs, with a
few TUIs leaning on FTXUI or Textual.

- [GitHub profile](https://github.com/Mark44928)
- [Project hub](https://mark44928.github.io/Mark44928/)
- [TuxMorph](https://github.com/Mark44928/TuxMorph) · [SnakTUI](https://github.com/Mark44928/SnakTUI) · [Pythonator](https://github.com/Mark44928/Pythonator)

## License

MIT, see [LICENSE](LICENSE).
