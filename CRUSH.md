# AGENTS.md — PlusaChess

## What this is

A terminal chess game in C++17 + FTXUI. Single binary, no runtime deps beyond
libc/pthread. The rules come from the vendored chess-library (MIT); the
opponents are external: Stockfish over UCI (`make engine` fetches it — the
engine bytes are never committed) and, in "play with online AI" mode, free
LLMs from the keyless Kilo gateway through `curl`. Both spawn as subprocesses,
never linked. FTXUI and chess.hpp are vendored in `third_party/`.

## Build & gate

```sh
make          # build
make check    # smoke test + -fsyntax-only (zero -Wall -Wextra warnings)
make run      # build and play
make engine   # fetch Stockfish (optional; the vs-mode opponent)
```

- **Compiler:** `clang++` (Termux default), C++17, `-Wall -Wextra -O2`
- **RAM:** ~1.5 GB free on this device. FTXUI compile is heavy — use `-j2` max.
- **TMPDIR:** always inject `TMPDIR=/data/data/com.termux/files/usr/tmp`.

## Layout

```
src/
  chess.h      — game API: board, moves, FEN/SAN/draws (pimpl; library-free)
  chess.cpp    — adapter over the vendored chess-library (rules authority)
  uci.h        — Stockfish UCI bridge (external opponent; header-only)
  llm.h        — keyless Kilo gateway client for the online-AI mode (header-only)
  main.cpp     — FTXUI rendering, input handling, game loop
third_party/
  ftxui.hpp    — FTXUI amalgamated header (v7.0.0)
  ftxui.cpp    — FTXUI amalgamated source
  LICENSE      — FTXUI (MIT)
  chess.hpp    — chess-library single header (MIT; rules authority)
  chess-library-LICENSE
scripts/
  fetch-engine.sh — pinned, unmodified Stockfish download (`make engine`)
engines/       — fetched engine binaries (gitignored; never committed)
tests/
  smoke.sh         — rules/perft/SAN/FEN unit tests + live UCI bridge test
                     (live test skips when no engine exists anywhere)
  install-smoke.sh — install.sh dry-run/install/uninstall
.github/workflows/ — ci.yml (make check) + pages.yml (GitHub Pages)
docs/          — screenshot.txt
install.sh     — build + install with manifest and safe uninstall (engine included)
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

- Chess logic lives behind the `ChessBoard` adapter in `chess.cpp`; no rules
  are hand-rolled. The authority is the vendored chess-library
  (`third_party/chess.hpp`, MIT, single header, perft-verified). `chess.h` is
  pimpl'd and stays library-free so `main.cpp` compiles fast. The adapter
  keeps the game's FEN conventions where they predate the library:
  `fullFen()` always emits the double-push ep target (the library filters
  unreachable ones out of its own FEN), and `positionKey()` counts only a
  *legal* ep capture for repetition identity (FIDE 9.2.3.1). `setFen`
  validates strictly (king counts, castling-vs-rook consistency, ep geometry)
  before touching the library; rejections leave the board untouched. Test
  positions are FEN strings — `setPiece`/`setSideToMove` are gone. The suite
  pins perft(3) = 8902 through the adapter.
- Stockfish integration (`src/uci.h`): the engine IS the vs opponent — the
  hand-rolled minimax engine was removed; there is no fallback AI. Lookup
  order: `$PLUSACHESS_STOCKFISH`, `stockfish` on `$PATH`, then the bundled
  `engines/<platform>/stockfish` next to the executable (or
  `<prefix>/lib/plusachess/stockfish` when installed). `make engine`
  (scripts/fetch-engine.sh) downloads the unmodified official release binary,
  sha256-pinned; `engines/` is gitignored — never commit engine bytes
  (GPLv3 + repo weight; spawning a separate process over UCI keeps PlusaChess
  MIT — see README "Engine licensing"). Invariants: engine output is untrusted
  — `matchUciMove` re-validates every bestmove against `legalMoves()` before
  commit, overwriting the promotion piece from the UCI char (the library
  models one promotion move per push); a missing engine bounces mode [2] back
  to the menu, a mid-game death pauses with a status hint — `r`/`u`/`s`/`q`
  still respond; all reads are select()-bounded, so a hung engine cannot
  wedge the TUI.
- Online AI mode (`src/llm.h`, menu `[3]`): a free LLM plays Black via the
  keyless Kilo gateway (OpenAI-compatible). Invariants: keyless means NO
  Authorization header ever (the gateway 401s unverifiable bearers); free
  filter = `:free` suffix OR `isFree` flag — zero pricing alone is not proof;
  model replies arrive through an MCP-style contract — a `make_move` tool
  call (tools sent with `tool_choice: "auto"`; some free-pool models reject
  forced choices), then `{"move": ...}` JSON content, then raw UCI text —
  all untrusted: `extractUciMove` + `matchUciMove` re-validate the candidate
  against `legalMoves()` before commit, one corrective retry, then a pause;
  HTTP runs through `curl` subprocesses under
  the UCI bridge's rules (deadline-bounded reads, SIGPIPE ignored, reaped with
  escalation); no curl → the mode explains itself, the rest of the game is
  unaffected. Anonymous cap 200 req/h per IP. The mini JSON parser turns
  malformed remote bytes into Null, never a crash; smoke tests pin the filter,
  escapes/surrogates, and extraction without network. Transient DNS/connect
  failures (curl exit 6/7) retry once; the last good catalog is cached
  best-effort (`~/.cache/plusachess/free-models.txt`, ids one per line) and
  used when a fetch fails — the picker then says "cached list - offline" —
  because a network hiccup must not lock mode [3] out. Slow gateway calls
  (chat completion, catalog fetch) run on detached workers so the TUI keeps
  rendering a thinking/fetching status; a worker never touches the board
  (everything it needs is captured by value at launch), writes its result
  under a mutex, and posts a Custom wake-up event only while `loopOpen` —
  main closes that flag right after `screen.Loop` returns and before the
  screen can die. Results apply on the main thread; keys that would race a
  pending result (`r`/`u`/`U`/`l`/`s`/`1`/`2`/`3`) are swallowed while busy.
  PGN/FEN overlays render unbordered so terminal selection copies clean
  text; `c` exports via `llm::exportText` — clipboard through
  `termux-clipboard-set` when present, else a file in the cache dir.
- Rendering and input in `main.cpp`.
- Run `make check` before claiming done.