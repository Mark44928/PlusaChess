# PlusaChess

[![CI](https://github.com/Mark44928/PlusaChess/actions/workflows/ci.yml/badge.svg)](https://github.com/Mark44928/PlusaChess/actions/workflows/ci.yml)
[![Pages](https://github.com/Mark44928/PlusaChess/actions/workflows/pages.yml/badge.svg)](https://github.com/Mark44928/PlusaChess/actions/workflows/pages.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

A cool-looking terminal chess game built with C++17 and [FTXUI](https://github.com/ArthurSonzogni/FTXUI).

![Board](docs/screenshot.txt)

<!-- screenshots -->

## Screenshots

## Features

- **Pass & Play** — two humans alternate on the same terminal
- **vs AI** — play against a minimax AI with alpha-beta pruning
- Unicode chess pieces with colored board, file/rank coordinates
- Two ways to move: cursor-driven (arrows + Enter) or typed algebraic (`e2e4`)
- Legal-move highlighting for the selected piece (dots for quiet moves,
  magenta for captures), last-move and king-in-check highlighting
- Move list panel in standard algebraic notation (SAN), updated live
- **Undo / redo** with full game history
- **FEN import/export** (`l` loads a position, `F` shows the full six-field FEN)
- **PGN export** (`p` shows a standards-formatted PGN with headers and result)
- Check, checkmate, stalemate detection; game-over screen with rematch
- Castling, en passant, and pawn promotion with piece choice (underpromotion)
- Draws: insufficient material, threefold repetition, fifty-move rule (declared automatically)
- In-app help overlay (`?` or `F1`)

## Build

```sh
make        # build the binary
make run    # build and run
make check  # run smoke tests + syntax check
```

Requires a C++17 compiler (clang ≥ 5, GCC ≥ 7) and pthread. FTXUI is vendored
in `third_party/` as an amalgamated header + source — no external dependencies.

## Install

```sh
./install.sh                 # build and install to $PREFIX (or ~/.local)
./install.sh --prefix DIR    # install elsewhere
./install.sh --uninstall     # remove a recorded install
```

## Usage

```sh
./plusachess
```

On launch, pick a mode:

- `[1]` Pass & Play
- `[2]` vs AI (you play White)
- `[q]` Quit

### Controls

| Key | Action |
|-----|--------|
| `←` `→` `↑` `↓` | Move the cursor (underlined square) |
| `Enter` | Select a piece / move to a marked square, or submit a typed move |
| `a`–`h`, `1`–`8` | Type a move (e.g. `e2e4`) |
| `Backspace` | Delete last character |
| `Esc` | Clear input / cancel selection |
| `u` / `U` | Undo / redo |
| `l` | Load a FEN position |
| `p` / `F` | Show PGN / FEN (copy via terminal selection) |
| `?` or `F1` | Help overlay |
| `r` | Restart game |
| `s` | Resign (back to mode menu) |
| `q` | Quit |

## How to play

**Cursor mode:** arrow keys move the cursor (underlined). Press `Enter` on one
of your pieces to select it — legal destinations light up (`•` for quiet moves,
magenta for captures) — then move the cursor to a destination and press `Enter`.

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
- **Magenta** — capture available for the selected piece
- **Green** — last move origin/destination
- **Red king** — king is in check
- **Underline** — cursor position

### FEN and PGN

- `F` shows the full six-field FEN of the current position (board, side to
  move, castling, en passant, halfmove clock, fullmove number).
- `l` loads a position from a typed or pasted FEN (4–6 fields; invalid input
  is rejected without touching the game).
- `p` shows the game as PGN with `[Event]`/`[White]`/`[Black]`/`[Result]`
  headers and SAN movetext. Copy it with your terminal's selection/copy.

## AI

The AI uses minimax with alpha-beta pruning at depth 2 with a simple
material + central-control evaluation. It plays Black in vs-AI mode.
Undo steps back past the AI reply so you can retry a move.

## More from Mark44928

Built by [Mark44928](https://github.com/Mark44928) — dependency-free Termux + Linux tools, games, calculators, themes and offline-first web PWAs.

- [GitHub profile](https://github.com/Mark44928)
- [Project hub](https://mark44928.github.io/Mark44928/)
- [TuxMorph](https://github.com/Mark44928/TuxMorph) · [SnakTUI](https://github.com/Mark44928/SnakTUI) · [Pythonator](https://github.com/Mark44928/Pythonator)

## License

MIT — see [LICENSE](LICENSE).