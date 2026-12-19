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

## Layout

```
src/
  chess.h      — game API: board, moves, FEN/SAN/draws (pimpl; library-free)
  chess.cpp    — adapter over the vendored chess-library (rules authority)
  uci.h        — Stockfish UCI bridge (external opponent; header-only)
  llm.h        — keyless Kilo gateway client for the online-AI mode (header-only)
  analysis.h   — pure analysis math for the game review (header-only)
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
  wedge the TUI. `newGame()` sends `ucinewgame` then `isready` before
  waiting for `readyok` — `ucinewgame` itself produces no reply, and reading
  without the isready froze every vs-Stockfish start for the 5 s timeout.
  `setOption(name, value)` sends setoption + isready/readyok and returns
  false on a dead engine. The bot roster (`src/bots.h`, picked at the mode
  menu with `[d]` opening `Overlay::BotPick`; Enter saves the choice to
  `~/.config/plusachess/bot.txt`, Esc cancels) replaces the old
  Easy/Normal/Hard levels:
  eight named opponents Fib (random, engine-free) .. Nox (maximum strength).
  Each bot talks Chess.com-style (bot chat: intro at game start, reactions to
  player moves, comments on its own moves, end lines on checkmate/draw;
  chatPct is the per-move chance — weak bots chatty, Nox 3% and mostly
  ellipses).
  `startNewGame` applies each bot's UCI options via `applyBotOptions`
  (`UCI_LimitStrength` + `UCI_Elo` when the bot targets Elo, else `Skill
  Level`, `Threads`, `Hash`, `MultiPV` 1) BEFORE `ucinewgame`, after
  restarting a dead engine. `Stockfish::think(fen, ms, out, depth)` caps depth
  for weak bots; blunder bots roll a random legal move before searching.
  Fib never starts the engine, so it plays without Stockfish installed.
  Online AI always plays Black (humanSide forced White at pick).
- Play as Black (vs the bot / Blindfold): `humanSide` in `main.cpp`,
  toggled by Settings `c` and persisted in `~/.config/plusachess/side.txt`.
  The engine is the side that is NOT `humanSide`: `maybeAI` queues it when
  `board.sideToMove() != humanSide`, `startNewGame` sets
  `boardFlipped = (humanSide == Black)`, moves the cursor to e7 and calls
  `maybeAI()` when White (the engine) starts; undo/redo step back past the
  reply whenever `history[target].board.sideToMove() != humanSide` and replay
  the engine move when the restored position is `!= humanSide`; PGN names
  swap (`Stockfish`/`Human`).
- Move turn gate: `humanToMove()` — Play on Person always; VsAI only on
  `humanSide`; VsOnline only for White. `cursorAction()` and the typed-move
  Enter submit both refuse with "Wait - <engine> is moving." when it is the
  engine's turn. Before this gate the cursor/typed moves could play FOR the
  engine while it was thinking (a seconds-long window with the online AI).
- Hint (key `H` — uppercase, because lowercase `h` must stay the h-file in
  typed moves, like the `f`-flip lesson): asks the game Stockfish for its
  preferred move in the current position and prints `Hint: <san> (<uci>)` in
  the status line. Deferred via `pendingHint` + a Custom event exactly like
  `pendingAi` (status renders first); uses the main `engine` (starts it
  lazily in P&P), always searches at full strength (LimitStrength off,
  Skill Level 20 / 800 ms) and restores the chosen bot afterwards via
  `applyBotOptions`; engine init failures report a status and no move is
  touched. Works in Blindfold too (the hint is text).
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
  escapes/surrogates, and extraction without network. Completion budget
  `kChatMaxTokens` = 8000 (about 8K, under the 8192 cap of the smallest free
  model; reasoning models bill thinking tokens against
  max_tokens; 600 made reasoners end `finish_reason: length` with
  content:null and no tool call every turn — reproduced on
  ~recursive/flint-latest:free); curl `--max-time` 90 / read deadline 100 s
  for slow reasoners. `moveCandidateFromReply` is the pure reducer (tool
  call -> JSON content -> raw text; `reasoning` is never parsed for a move):
  empty + finish_reason "length" -> "reply hit the token limit while
  reasoning - try a non-reasoning model", otherwise "empty reply
  (reasoning-only or refused)". Transient DNS/connect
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
  text; `c` exports: the file write is instant (`llm::saveExport`), the
  clipboard handoff runs on a detached worker (`llm::copyToClipboard` wraps
  `timeout 15 termux-clipboard-set`, which takes 3-9 s to wake Termux:API on
  Android) so the TUI keeps rendering the busy spinner and stays responsive.
  The worker rides the ai protocol as phase 4 (`launchCopy` sets busy +
  status "Copying PGN to clipboard..."; the Custom handler clears busy and
  sets `copyHint`/`statusMsg` to `copied to clipboard` or
  `saved: ~/.cache/plusachess/last.pgn` via `llm::shortPath`, so the line
  fits 80 columns). Copy closes the overlay at once and reports in the
  status line (game over: inside the GAME OVER banner, since the status
  line is hidden there). `copyHint` is cleared by `postMoveStatus`,
  `restore`, `resetGameState` and PGN/FEN overlay close, so a mid-game copy
  never leaks into a later game-over banner. Gotcha: a lone ESC after a
  blocking `std::system` clipboard call gets swallowed by FTXUI's escape
  parser (it pairs with the next key as Alt+key and the 50 ms Timeout flush
  does not recover it) - the copy flow must never depend on ESC.
- Game-over screen: the GAME OVER banner carries the result (and the copy
  note); the footer lists `[r]ematch [m]enu [u]ndo [p]PGN [F]FEN [A]nalyse
  [q]uit` plus a dim "c inside PGN/FEN copies & closes" line (do NOT repeat
  the result in the footer - it used to be duplicated). `p`/`F` work on
  game over (`p`/`F` clear copyHint on open). `v` flip and `t` theme sit
  before the game-over guard so they keep working on game over.
- Status line overflow: the in-game footer must never exceed ~78 columns.
  When prefix + status + input hint don't fit, the message gets its own
  full line (truncated with `truncText`); a bare FTXUI hbox overlapped the
  prefix with the message (the quit prompt read "MoQuit this game? Press
  ..."). `textWidth` counts UTF-8 code points (braille spinner = 1 cell).
- Game analysis (`src/analysis.h`, keys `A` any time / `a` on game over
  only — lowercase `a` must stay an a-file move character during play,
  shared gating via `tryAnalyse()`): Chess.com-style review computed
  by the bundled Stockfish via `Stockfish::analyse()` (go depth+movetime,
  deepest info score kept). The worker captures FENs/SANs by value and runs
  its OWN engine instance — the live board is never touched; the busy flag gates
  the racing keys; progress ticks post Custom events like the LLM worker.
  All math is pure (no board/engine/I/O) and pinned by the smoke suite:
  lichess win% + accuracy formulas, chess.com V2 expected-points bands,
  lila mate rules, best-move-never-judged. UCI scores are SIDE-TO-MOVE
  relative (spec: "the engine's point of view"): the worker records whose
  turn each searched position had and `analysis.h`'s `Eval` helpers
  normalize to White — `mate 0` means the side to move is mated NOW and
  `bestmove (none)` is a valid terminal result, never a failure. Brilliant/
  Great/Book are rating-dependent or unpublished — deliberately absent.
  Phases: opening ≤ 10 full moves, endgame ≥ 25 moves or non-pawn material
  ≤ 13 points (documented approximation). The overlay's board preview replays
  `AIState.fens` (position before each analysed move, handed to the main
  thread like plies/summary): the preview shows the position AFTER the
  selected move.
- Menu & play round: mode `[1]` is "Play on Person" (the enum stays
  `Mode::PassAndPlay`); `[4]` Blindfold = VsAI with `blind` set — the board
  area renders a BLINDFOLD panel (move list + status carry the game),
  arrows/Enter-on-cursor are disabled with a hint, and `postMoveStatus`
  announces every move ("e5 played - White to move."). Blindfold uses
  `humanSide` too ("Blindfold: you are Black. Type moves like e2e4.").
- Settings overlay (key `s` at the mode menu only): `t` cycles `themeAt()`
  (each row previews the theme's six swatches: light/dark/last-move/capture,
  rendered with `bgcolor`),
  `v` toggles the flip (ungated at the menu - it is a display
  preference; the in-game `v` stays P&P-only), `c` toggles `humanSide` (White/Black vs
  the bot / Blindfold); Esc or any other key closes.
  Display: bracketed keys `[t]`/`[v]`/`[c]` in one key column, values
  padded to a fixed column, dim sub-lines for the theme swatch legend,
  separators between groups, and the footer
  `[Esc] or any other key closes` - the same bracketed notation as the menu
  and game-over footers, every line <= 64 cols so the bordered box keeps
  margin (the old engine-level line ran into the border). `kHelpText` and
  `--help` use the same `[t]`/`[v]`/`[c]`/`[Esc]` notation.
  Resign is NOT in Settings - in an active game `s` resigns again (and is
  busy-gated); `t`/`v` also stay as direct in-game shortcuts. The flip key
  must never be an a-h/1-8 move character - `f` once stole the f-file and
  broke every typed move like f2f3. The menu
  footer always shows the `[s] Settings` line, and the chosen theme
  persists across sessions in `~/.config/plusachess/theme.txt` (`saveTheme`
  on every cycle, `loadTheme` at startup); the bot and side persist in
  sibling `bot.txt` and `side.txt` through the same `loadSettingInt` /
  `saveSettingInt` helpers.
- Quit guard: `q` mid-game (moves played, not game over) arms a
  confirmation - a second `q` exits, any other key disarms; the menu and
  game-over quit immediately. `confirmQuit` resets on every non-q event.
- Flip: display rows/cols map through br/bc in `boardRows`, arrow directions
  invert, and square colors are flip-invariant ((r+c)%2 survives a 180°
  rotation).
- `themeAt()` themes (Blue/Green/Purple/Wood/Ocean/Slate/Night): each theme
  carries the two highlight colors that must never match its squares
  (lastMove, capture); cursor white, check red, target cyan, select yellow
  are universal. RGB themes downgrade through `Color::RGB` to 256/16 per
  the terminal's detected support; the table is a function-local static
  because that query is only safe at runtime. `squareStyle` reads
  `themeIdx`.
- The menu footer shows a random tip (`refreshTip` never repeats one) and
  `?` opens help from the menu.
- Analysis engine line: after `summarize`, the worker fills `AIState.coach`
  from `analysis::coachLine(summary, plies)` - a deterministic one-liner
  (worst blunder/erred move + accuracy comparison, clipped to 68 chars),
  pinned by smoke tests. The earlier Kilo-gateway LLM coach was replaced:
  the gateway proved too flaky, and no network call remains in analysis.
- Online-AI moves show the model's own reply (first line, clipped to 58)
  in the status line after the move commits.
- Every wait is visible: `AIState.busy` (atomic) drives a 300 ms heartbeat
  thread that posts Custom events, so a braille spinner animates in the status
  line while any worker runs, and the game-over footer shows the analysis
  progress too (the static result line alone looked hung). Analysis progress
  ticks after every ply. The VsAI engine call is synchronous: `maybeAI`
  defers it one loop iteration (`pendingAi` + Custom) so "Stockfish is
  thinking..." renders before the freeze; `runVsAiMove` runs it from the
  Custom handler. The hint search (`pendingHint` + Custom → `runHint`) uses
  the same one-frame deferral. Never call `engine.think` on the main thread
  without that deferral.
- Rendering and input in `main.cpp`.
- Board geometry lives in two places: the `CELL_W` constant and
  `boardRows()` (labels, cells, and padding all derive from it).
- Pieces render as **bold Unicode glyphs** (filled symbols; white/black by
  foreground color). Pixel-art attempts (quarter-block and braille
  dot-matrix sprites) were built and rejected — they read as unrecognizable
  chunks on Termux. Do not reintroduce sprite art without a fresh user
  verdict.
- Moves are keyboard-only by design: cursor (arrows + Enter, shared
  `cursorAction()`) or typed (`e2e4`); the docs call arrows the easy way
  to play. Mouse/touch input was removed at the user's request — the app
  calls `screen.TrackMouse(false)`, so terminals keep normal mouse
  behavior. Do not reintroduce click handling without a fresh verdict.
- Run `make check` before claiming done.