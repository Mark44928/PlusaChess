# AGENTS.md — PlusaChess

## What this is

A terminal chess game in C++17 + FTXUI. Single binary, no runtime deps beyond
libc/pthread. FTXUI is vendored (amalgamated) in `third_party/`.

## Build & gate

```sh
make          # build
make check    # smoke test + -fsyntax-only (zero -Wall -Wextra warnings)
make run      # build and play
```

- **Compiler:** `clang++` (Termux default), C++17, `-Wall -Wextra -O2`
- **RAM:** ~1.5 GB free on this device. FTXUI compile is heavy — use `-j2` max.
- **TMPDIR:** always inject `TMPDIR=/data/data/com.termux/files/usr/tmp`.

## Layout

```
src/
  chess.h      — board representation, move generation, check/checkmate/draws
  chess.cpp    — chess engine implementation
  main.cpp     — FTXUI rendering, input handling, AI, game loop
third_party/
  ftxui.hpp    — FTXUI amalgamated header (v7.0.0)
  ftxui.cpp    — FTXUI amalgamated source
tests/
  smoke.sh         — chess module unit tests + TTY render check
  install-smoke.sh — install.sh dry-run/install/uninstall
.github/workflows/ — ci.yml (make check) + pages.yml (GitHub Pages)
docs/          — screenshot.txt
install.sh     — build + install with manifest and safe uninstall
index.html · robots.txt · sitemap.xml — GitHub Pages landing
Makefile
```

## Conventions

- **No FHS paths.** Termux shebangs only: `#!/data/data/com.termux/files/usr/bin/env bash`.
- **No root tooling.** No sudo/systemctl/chown.
- **Termux directive is global** (see `~/repos/AGENTS.md`).
- **Ponytail mode:** smallest change that fully works. No speculative abstractions.
- **Commit style:** short imperative subject. Commit only when asked.

## Adding features

- Chess logic goes in `chess.h`/`chess.cpp` (pure, no FTXUI deps).
- Rendering and input in `main.cpp`.
- Run `make check` before claiming done.