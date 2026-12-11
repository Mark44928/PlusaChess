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
- Unicode chess pieces with colored board
- Legal move highlighting, check/checkmate/stalemate detection
- Castling, en passant, and pawn promotion with piece choice (underpromotion)
- Draws: insufficient material, threefold repetition, fifty-move rule (declared automatically)
- Move entry in standard algebraic notation (`e2e4`, `g1f3`, etc.)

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
| `a`–`h`, `1`–`8` | Type a move (e.g. `e2e4`) |
| `Enter` | Submit the typed move |
| `Backspace` | Delete last character |
| `Esc` | Clear input |
| `r` | Restart game |
| `q` | Quit |

## How to play

Type the origin and destination squares in algebraic notation and press Enter:

```
e2e4    — pawn from e2 to e4
g1f3    — knight from g1 to f3
e1g1    — castle king-side (O-O)
```

The board highlights:
- **Yellow** — currently selected square
- **Green** — last move origin/destination
- **Blue** — legal destinations for the selected piece

## AI

The AI uses minimax with alpha-beta pruning at depth 2 with a simple
material + central-control evaluation. It plays Black in vs-AI mode.

## More from Mark44928

Built by [Mark44928](https://github.com/Mark44928) — dependency-free Termux + Linux tools, games, calculators, themes and offline-first web PWAs.

- [GitHub profile](https://github.com/Mark44928)
- [Project hub](https://mark44928.github.io/Mark44928/)
- [TuxMorph](https://github.com/Mark44928/TuxMorph) · [SnakTUI](https://github.com/Mark44928/SnakTUI) · [Pythonator](https://github.com/Mark44928/Pythonator)

## License

MIT — see [LICENSE](LICENSE).