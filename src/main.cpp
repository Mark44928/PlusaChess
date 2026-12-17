#include "ftxui.hpp"

#include <unistd.h>

#include <algorithm>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "chess.h"
#include "llm.h"
#include "uci.h"

using namespace ftxui;
using namespace plusachess;

namespace {

// Solid glyphs for both colors; the foreground color distinguishes the side.
const std::vector<std::string> PIECE_GLYPHS = {
    " ",  // Empty
    "♟",
    "♞",
    "♝",
    "♜",
    "♛",
    "♚",
};

std::string glyph(Piece p) {
    if (p.type == PieceType::Empty) return " ";
    return PIECE_GLYPHS[static_cast<int>(p.type)];
}

Side squareColor(int r, int c) { return ((r + c) % 2 == 0) ? Side::White : Side::Black; }

// Per-move search budget for the Stockfish bridge: caps the UI stall and
// battery drain on phones. Raise for a stronger (slower) engine.
constexpr int kSfMoveTimeMs = 600;

std::string sideName(Side s) { return s == Side::White ? "White" : "Black"; }

// Wrap text at `width` columns, preferring spaces (FEN fields) as break
// points and hard-breaking unbroken tokens. Used so long FEN strings fit
// the classic 80-column terminal.
std::string wrapText(const std::string& s, size_t width = 72) {
    std::string out;
    size_t i = 0;
    while (i < s.size()) {
        size_t end = std::min(s.size(), i + width);
        if (end < s.size()) {
            size_t sp = s.rfind(' ', end);  // last space at or before `end`
            if (sp != std::string::npos && sp > i) end = sp;
        }
        out += s.substr(i, end - i);
        i = end;
        if (i < s.size()) {
            out += '\n';
            if (s[i] == ' ') ++i;  // drop the break space
        }
    }
    if (out.empty()) out = " ";
    return out;
}

// Split a string on newlines into FTXUI text elements (always ≥1 element).
Elements textLines(const std::string& s) {
    Elements lines;
    std::istringstream is(s);
    std::string line;
    bool any = false;
    while (std::getline(is, line)) {
        lines.push_back(text(line));
        any = true;
    }
    if (!any) lines.push_back(text(""));
    return lines;
}

const char* const kHelpText =
    "Move a piece (either method)\n"
    "  Arrows       move the cursor (underlined square)\n"
    "  Enter        select a piece, then Enter on a marked square\n"
    "  a-h, 1-8     type a move like e2e4, Enter submits it\n"
    "  Backspace    edit the typed move          Esc  clear/cancel\n"
    "\n"
    "Game\n"
    "  u / U        undo / redo\n"
    "  l            load a FEN position\n"
    "  p / F        show PGN / FEN (copy via terminal selection)\n"
    "  r            restart game\n"
    "  s            resign (back to mode menu)\n"
    "  q            quit\n"
    "  ? or F1      this help\n"
    "\n"
    "Board colors\n"
    "  Yellow       selected piece\n"
    "  Cyan dot     legal destination    Magenta  capture available\n"
    "  Green        last move            Red king   king in check\n";

const char* const kMenuMsg =
    "Select mode: [1] Pass & Play  [2] vs Stockfish  [3] Play with online AI  [q] Quit";

// The online-AI contract, sent as the system message every move. Precise on
// purpose: vague prompts made weak free models wander (prose, invented
// moves). Structured reply = make_move tool call, then JSON content,
// then raw text — all three are re-validated against legalMoves() before
// anything commits.
const char* const kLlmSys =
    "You are PlusaChess. You play Black; the human plays White.\n"
    "Each turn the user message provides two lines:\n"
    "  FEN: <the current position, standard six-field notation>\n"
    "  Your legal moves: <every legal move for Black, comma-separated, UCI notation>\n"
    "Your one job: choose Black's next move.\n"
    "Reply by calling the make_move tool exactly once, passing a move copied exactly\n"
    "from the legal list (UCI: e2e4 for a quiet move, e7e8q for a promotion).\n"
    "Fallback if tool calling is unavailable: reply with only {\"move\": \"<uci>\"}.\n"
    "Never play a move outside the legal list. No analysis, no prose, no comments.\n"
    "One move per turn; then the game sends you the new position.";

}  // namespace

// Full game state captured for undo/redo snapshots.
namespace plusachess {
struct Snapshot {
    ChessBoard board;
    std::map<std::string, int> posHistory;
    std::vector<std::string> sans;
    bool gameOver = false;
    std::string resultStr;
    std::string resultTag = "*";  // PGN result: 1-0, 0-1, 1/2-1/2 or *
};
}  // namespace plusachess

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            std::cout
                << "PlusaChess - terminal chess (C++17 + FTXUI)\n"
                << "\n"
                << "Usage: plusachess [--help]\n"
                << "\n"
                << "Runs as a fullscreen terminal UI (needs a TTY).\n"
                << "\n"
                << "Modes: [1] pass & play  [2] vs Stockfish (engine via "
                << "'make engine' or any stockfish on PATH)  "
                << "[3] play with online AI (Kilo gateway free models, needs curl)\n"
                << "\n"
                << "In game:\n"
                << "  Arrows + Enter    cursor-driven moves (legal destinations highlighted)\n"
                << "  a-h, 1-8 + Enter  type moves like e2e4\n"
                << "  u / U             undo / redo\n"
                << "  l                 load a FEN position\n"
                << "  p / F             show PGN / FEN\n"
                << "  ? or F1           help     r restart   s resign   q quit\n";
            return 0;
        }
    }

    // The fullscreen UI needs a terminal; without one FTXUI would spin
    // forever emitting escape codes. Fail fast with a clear message instead.
    if (!isatty(STDOUT_FILENO)) {
        std::cerr << "PlusaChess needs a terminal (TTY) to run. "
                  << "Use --help for usage.\n";
        return 1;
    }

    ChessBoard board;
    auto screen = ScreenInteractive::Fullscreen();

    enum class Mode { PassAndPlay, VsAI, VsOnline };
    enum class Overlay { None, Help, Pgn, Fen, LoadFen, ModelPick };
    Mode mode = Mode::PassAndPlay;
    Overlay overlay = Overlay::None;
    std::string fenBuf;  // FEN being typed/pasted in the Load-FEN overlay
    // Stockfish bridge state (see src/uci.h): the engine IS the vs-AI
    // opponent. Found via $PLUSACHESS_STOCKFISH, PATH, or the bundled
    // engines/<platform>/ copy ('make engine'). A missing engine bounces
    // mode [2] back to the menu; Pass & Play never needs it.
    const std::string stockfishExe = findStockfish();
    Stockfish engine;  // RAII: stopped when main returns
    // Online AI state (see src/llm.h): Kilo gateway keyless free models via
    // curl. curlExe is resolved once; mode [3] refetches the catalog each
    // time it is chosen (free-model availability churns).
    const std::string curlExe = llm::findCurl();
    std::vector<llm::Model> freeModels;
    int modelSel = 0;
    int modelScroll = 0;
    bool modelsCached = false;  // picker shows a cached list when offline
    std::string pickedModel;
    std::string statusMsg = kMenuMsg;
    std::string inputBuf;
    bool showMenu = true;
    Square cursor{6, 4};  // starts on e2
    Square selected{-1, -1};
    std::vector<Square> legalTargets;  // destinations for the selected piece
    bool gameOver = false;
    std::string resultStr;
    std::string resultTag = "*";
    bool moveError = false;  // show last status in red (wrong/incomplete move)
    std::map<std::string, int> posHistory;  // repetition counting (FIDE 9.2)
    std::vector<std::string> sans;          // moves played, in SAN
    std::vector<Snapshot> history;          // history[0] = position at game start
    size_t histPos = 0;                     // index of the snapshot on display
    bool awaitingPromotion = false;         // human pawn reached last rank
    Move pendingPromotion;                  // the move awaiting a piece choice

    // --- Async AI worker ---------------------------------------------------
    // Slow calls (an LLM completion, a catalog fetch) run on a detached
    // worker so the TUI keeps rendering a "thinking" status instead of
    // looking hung. Protocol: the worker captures value copies plus the
    // shared heap state (never the board, never main's stack), writes its
    // result under the mutex, and posts a Custom wake-up event only while
    // loopOpen. main closes loopOpen right after screen.Loop returns and
    // before the screen can die, so a late worker never touches a destroyed
    // screen. Results are always applied on the main thread.
    struct AIState {
        std::mutex mtx;
        bool loopOpen = true;
        bool done = false;
        int phase = 0;  // 1 = LLM reply, 2 = model fetch
        std::string text;
        std::string err;
        std::vector<llm::Model> models;
    };
    auto ai = std::make_shared<AIState>();
    bool aiBusy = false;   // a worker is in flight; gates racing keys
    int llmAttempt = 0;    // corrective-retry counter (max two attempts)
    std::string copyHint;  // result line shown inside the PGN/FEN overlays

    auto launchLLM = [&](const std::string& sys, const std::string& usr) {
        aiBusy = true;
        statusMsg = pickedModel + " is thinking...";
        moveError = false;
        std::thread([ai, screenPtr = &screen, curlExe, pickedModel, sys, usr] {
            std::string content, err;
            const bool ok =
                llm::chatCompletion(curlExe, pickedModel, sys, usr, content, err);
            std::lock_guard<std::mutex> lk(ai->mtx);
            ai->done = true;
            ai->phase = 1;
            ai->text = ok ? content : std::string();
            ai->err = ok ? std::string() : err;
            if (ai->loopOpen) screenPtr->PostEvent(Event::Custom);
        }).detach();
    };

    auto launchFetch = [&]() {
        aiBusy = true;
        statusMsg = "Fetching free models from the Kilo gateway...";
        moveError = false;
        std::thread([ai, screenPtr = &screen, curlExe] {
            std::vector<llm::Model> models;
            std::string err;
            const bool ok = llm::fetchFreeModels(models, err);
            std::lock_guard<std::mutex> lk(ai->mtx);
            ai->done = true;
            ai->phase = 2;
            ai->models = ok ? std::move(models) : std::vector<llm::Model>{};
            ai->err = ok ? std::string() : err;
            if (ai->loopOpen) screenPtr->PostEvent(Event::Custom);
        }).detach();
    };

    // Record the current position and return how many times it has occurred.
    auto recordPosition = [&]() {
        return ++posHistory[board.positionKey()];
    };

    auto snapshotNow = [&]() {
        Snapshot s;
        s.board = board;
        s.posHistory = posHistory;
        s.sans = sans;
        s.gameOver = gameOver;
        s.resultStr = resultStr;
        s.resultTag = resultTag;
        return s;
    };

    auto restore = [&](const Snapshot& s) {
        board = s.board;
        posHistory = s.posHistory;
        sans = s.sans;
        gameOver = s.gameOver;
        resultStr = s.resultStr;
        resultTag = s.resultTag;
        selected = {-1, -1};
        legalTargets.clear();
        inputBuf.clear();
        moveError = false;
        awaitingPromotion = false;
    };

    // Wipe everything back to a fresh board in the current mode.
    auto resetGameState = [&]() {
        board.reset();
        posHistory.clear();
        sans.clear();
        history.clear();
        histPos = 0;
        gameOver = false;
        resultStr.clear();
        resultTag = "*";
        selected = {-1, -1};
        cursor = {6, 4};
        legalTargets.clear();
        inputBuf.clear();
        moveError = false;
        awaitingPromotion = false;
        overlay = Overlay::None;
        recordPosition();
        history.push_back(snapshotNow());
    };

    auto startNewGame = [&]() {
        resetGameState();
        showMenu = false;
        statusMsg = (mode == Mode::VsAI) ? "White to move. You are White."
                                         : "White to move.";
        // vs Stockfish: the engine must be up before the game starts; a
        // missing or broken engine bounces back to the menu with a hint.
        // Rematches reuse the running process (ucinewgame resets its state).
        if (mode == Mode::VsAI) {
            if (stockfishExe.empty() ||
                (!engine.running() && !engine.start(stockfishExe))) {
                showMenu = true;
                statusMsg = stockfishExe.empty()
                    ? "Stockfish not found - run 'make engine' (or pkg install stockfish)."
                    : "Stockfish failed to start - check the engine binary.";
                return;
            }
            engine.newGame();
        }
    };

    // After a move, detect automatic draws (dead position, 50-move, repetition).
    // Returns true and sets resultStr if the game is drawn.
    auto checkDraw = [&]() -> bool {
        if (board.insufficientMaterial()) {
            resultStr = "Draw: insufficient material.";
            resultTag = "1/2-1/2";
            return true;
        }
        if (board.halfmoveClock() >= 100) {  // 50 moves by each side
            resultStr = "Draw: fifty-move rule.";
            resultTag = "1/2-1/2";
            return true;
        }
        if (posHistory[board.positionKey()] >= 3) {
            resultStr = "Draw: threefold repetition.";
            resultTag = "1/2-1/2";
            return true;
        }
        return false;
    };

    // Check-aware status for the side to move (used outside move resolution).
    auto turnStatus = [&]() {
        Side side = board.sideToMove();
        if (board.isCheck(side)) return sideName(side) + std::string(" is in check!");
        return sideName(side) + std::string(" to move.");
    };

    // Set status/result after a move: checkmate, stalemate, then automatic draws.
    auto postMoveStatus = [&]() {
        Side side = board.sideToMove();
        if (board.isCheckmate(side)) {
            gameOver = true;
            resultStr = sideName(side == Side::White ? Side::Black : Side::White) +
                        std::string(" wins by checkmate!");
            resultTag = (side == Side::White) ? "0-1" : "1-0";
        } else if (board.isStalemate(side)) {
            gameOver = true;
            resultStr = "Draw by stalemate.";
            resultTag = "1/2-1/2";
        } else if (checkDraw()) {
            gameOver = true;
        } else {
            statusMsg = turnStatus();
        }
    };

    // Apply a move (already known legal) and update history + status.
    auto commitMove = [&](const Move& m) {
        std::string san = board.moveToSan(m);
        board.makeMove(m);
        recordPosition();
        sans.push_back(san);
        selected = {-1, -1};
        legalTargets.clear();
        inputBuf.clear();
        moveError = false;
        postMoveStatus();
        // A fresh move abandons any redo tail.
        if (histPos + 1 < history.size()) history.resize(histPos + 1);
        history.push_back(snapshotNow());
        histPos = history.size() - 1;
    };

    auto maybeAI = [&]() {
        if (gameOver) return;
        if (mode == Mode::VsAI) {
            if (board.sideToMove() != Side::Black) return;
            std::string uci;
            Move m{{-1, -1}, {-1, -1}};
            // Engine output is untrusted: matchUciMove re-validates the bestmove
            // against the legal moves before anything commits.
            if (engine.think(board.fullFen(), kSfMoveTimeMs, uci) &&
                matchUciMove(uci, board.legalMoves(), m) && m.from.row >= 0) {
                commitMove(m);
                return;
            }
            // Engine missing, dead, or wedged: the game pauses here rather than
            // inventing a move. r / u / s / q still respond.
            statusMsg = "Stockfish unavailable - [r] restart, [u] undo, [q] quit.";
            moveError = true;
            return;
        }
        if (mode != Mode::VsOnline || board.sideToMove() != Side::Black) return;
        if (aiBusy) return;  // a reply is already in flight
        // Online AI: one keyless chat completion per move, on the worker
        // thread so the TUI keeps rendering a "thinking" status instead of
        // looking hung. The reply is prose we do not trust — the Custom
        // handler re-validates it before committing, with one corrective
        // retry.
        llmAttempt = 0;
        launchLLM(
            kLlmSys,
            "FEN: " + board.fullFen() +
                "\nYour legal moves: " + llm::legalListUci(board.legalMoves()) +
                "\nCall make_move with exactly one move from that list.");
    };

    auto undo = [&]() {
        if (histPos == 0) {
            statusMsg = "Nothing to undo.";
            moveError = true;
            return;
        }
        size_t target = histPos - 1;
        // Vs AI: step back past the AI reply too, so the human can retry.
        if (mode == Mode::VsAI && target > 0 &&
            history[target].board.sideToMove() == Side::Black)
            --target;
        histPos = target;
        restore(history[histPos]);
        // Vs AI: a restored position with Black to move (e.g. a FEN loaded
        // with Black first) still needs the AI to reply, or the game would
        // sit waiting on nobody. The deterministic reply keeps history
        // consistent (commitMove truncates the redo tail). Set the status
        // afterwards so the AI's turn info does not clobber it.
        if (mode == Mode::VsAI && !gameOver && board.sideToMove() == Side::Black)
            maybeAI();
        statusMsg = "Move undone. " + turnStatus();
    };

    auto redo = [&]() {
        if (histPos + 1 >= history.size()) {
            statusMsg = "Nothing to redo.";
            moveError = true;
            return;
        }
        ++histPos;
        restore(history[histPos]);
        // Vs AI: if the restored position is Black to move (human move played,
        // AI reply not yet recorded), let the deterministic AI reply again.
        if (mode == Mode::VsAI && !gameOver && board.sideToMove() == Side::Black)
            maybeAI();
        statusMsg = "Move redone. " + turnStatus();
    };

    auto selectPiece = [&](Square sq) {
        selected = sq;
        legalTargets.clear();
        for (auto& m : board.legalMoves())
            if (m.from == sq) legalTargets.push_back(m.to);
        statusMsg = sideName(board.at(sq).color) +
                    " piece on " + std::string(1, char('a' + sq.col)) +
                    std::to_string(8 - sq.row) + " selected.";
        moveError = false;
    };

    // Enter on the cursor square while a piece is selected. Returns true if a
    // legal move (or a pending promotion) resulted.
    auto tryCursorMove = [&]() {
        for (auto& m : board.legalMoves()) {
            if (!(m.from == selected && m.to == cursor)) continue;
            if (m.promotion != PieceType::Empty) {
                awaitingPromotion = true;
                pendingPromotion = m;
                statusMsg = "Promote pawn: [q] Queen  [r] Rook  [b] Bishop  [n] Knight";
                moveError = false;
            } else {
                commitMove(m);
                maybeAI();
            }
            return true;
        }
        return false;
    };

    auto buildPgnDoc = [&]() {
        // The starting position decides move numbering (Black-to-move games
        // loaded from a FEN keep their fullmove number, e.g. "20... d5").
        Side firstSide = history.empty() ? Side::White : history[0].board.sideToMove();
        int firstNum = history.empty() ? 1 : history[0].board.fullmoveNumber();
        return buildPgn(sans, resultTag, firstSide, firstNum,
                        (mode == Mode::VsAI) ? "Human" : "White",
                        (mode == Mode::VsAI) ? "Stockfish"
                        : (mode == Mode::VsOnline) ? pickedModel
                                                   : "Black");
    };

    // Render one overlay full-screen (they replace the board while open).
    auto renderOverlay = [&]() -> Element {
        auto textBlock = [](const std::string& s) {
            Elements lines;
            std::istringstream is(s);
            std::string line;
            bool any = false;
            while (std::getline(is, line)) { lines.push_back(text(line)); any = true; }
            if (!any) lines.push_back(text(""));
            return vbox(std::move(lines));
        };
        Element body;
        if (overlay == Overlay::Help) {
            body = vbox({
                text("PlusaChess - Help") | bold | color(Color::YellowLight),
                separator(),
                textBlock(kHelpText),
                separator(),
                text("Press any key to close.") | dim,
            });
        } else if (overlay == Overlay::Pgn) {
            const std::string hint = copyHint.empty()
                ? std::string("c: copy, any other key: close")
                : copyHint;
            body = vbox({
                text("PGN - c copies it; no border, so selection stays clean") | bold |
                    color(Color::YellowLight),
                separator(),
                textBlock(buildPgnDoc()),
                separator(),
                text(hint) | dim,
            });
        } else if (overlay == Overlay::Fen) {
            const std::string hint = copyHint.empty()
                ? std::string("c: copy, any other key: close")
                : copyHint;
            Elements lines;
            lines.push_back(text("FEN - c copies it; no border, so selection stays clean") | bold |
                            color(Color::YellowLight));
            lines.push_back(separator());
            // Wrapped so the full six-field FEN fits an 80-column terminal.
            Elements fenLines = textLines(wrapText(board.fullFen()));
            lines.insert(lines.end(), fenLines.begin(), fenLines.end());
            lines.push_back(separator());
            lines.push_back(text(hint) | dim);
            body = vbox(std::move(lines));
        } else if (overlay == Overlay::ModelPick) {
            Elements lines;
            lines.push_back(text("Play with online AI - pick a free model") | bold |
                            color(Color::YellowLight));
            lines.push_back(text("Kilo gateway, keyless - anonymous cap 200 requests/h per IP") | dim);
            lines.push_back(separator());
            constexpr int kVisible = 14;
            const int count = static_cast<int>(freeModels.size());
            if (modelSel < modelScroll) modelScroll = modelSel;
            if (modelSel >= modelScroll + kVisible) modelScroll = modelSel - kVisible + 1;
            for (int i = modelScroll; i < count && i < modelScroll + kVisible; ++i) {
                const std::string line = (i == modelSel ? "> " : "  ") + freeModels[i].id;
                lines.push_back(i == modelSel
                    ? text(line) | bold | color(Color::CyanLight)
                    : text(line) | dim);
            }
            lines.push_back(separator());
            lines.push_back(text(std::to_string(count) + " free models" +
                                 (modelsCached ? " (cached list - offline)" : "") +
                                 " - Up/Down or j/k: move, "
                                 "Enter: play, Esc: back") | dim);
            body = vbox(std::move(lines));
        } else {  // LoadFen
            Elements lines;
            lines.push_back(text("Load FEN position") | bold | color(Color::YellowLight));
            lines.push_back(separator());
            lines.push_back(text("Type or paste a FEN, Enter to load, Esc to cancel:"));
            // Wrapped so a long pasted FEN stays visible at 80 columns.
            Elements inLines = textLines(wrapText(" " + fenBuf + "_"));
            for (auto& e : inLines) lines.push_back(e | color(Color::CyanLight));
            if (moveError && !statusMsg.empty())
                lines.push_back(text(statusMsg) | color(Color::RedLight) | bold);
            else
                lines.push_back(text(""));
            lines.push_back(text("e.g. rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1") |
                            dim);
            body = vbox(std::move(lines));
        }
        // PGN/FEN stay unbordered on purpose: terminal selection then copies
        // clean text instead of every line's box-drawing frame.
        if (overlay == Overlay::Pgn || overlay == Overlay::Fen) return body;
        return body | border | center;
    };

    auto renderer = Renderer([&] {
        if (overlay != Overlay::None) return renderOverlay();

        const int CELL_W = 3;
        Elements rows;

        // Top labels: blank corner + file letters aligned over cells.
        Elements topLabels;
        topLabels.push_back(text(" ") | size(WIDTH, EQUAL, 2));
        for (int c = 0; c < 8; ++c)
            topLabels.push_back(text(std::string(1, char('a' + c))) | center | size(WIDTH, EQUAL, CELL_W));
        rows.push_back(hbox(std::move(topLabels)));

        // King-in-check highlight target.
        Side stm = board.sideToMove();
        Square checkedKing{-1, -1};
        if (board.isCheck(stm)) checkedKing = board.findKing(stm);

        for (int r = 0; r < 8; ++r) {
            Elements cols;
            cols.push_back(text(std::string(1, char('1' + (7 - r)))) | center | size(WIDTH, EQUAL, 2));
            for (int c = 0; c < 8; ++c) {
                Square sq{r, c};
                Piece p = board.at(sq);
                bool isLight = (squareColor(r, c) == Side::White);
                // 16-color palette so squares render on any terminal (no truecolor
                // fallback to default background, which looked like gaps).
                Color bg = isLight ? Color::BlueLight : Color::Blue;

                Color fg = (p.color == Side::White) ? Color::White : Color::Black;
                // Pad the glyph with spaces to the cell width so the background
                // color fills every column (size() padding uses the default bg,
                // which showed up as vertical gaps between squares). Chess glyphs
                // are one column wide, so " X " fills a width-3 cell.
                std::string content = " " + glyph(p) + " ";

                bool isTarget = false;
                for (auto& t : legalTargets)
                    if (t.row == r && t.col == c) isTarget = true;
                bool isCapture = isTarget && p.type != PieceType::Empty;
                if (isTarget && p.type == PieceType::Empty) content = " • ";

                // Background layers: last move, then legal targets, then selection.
                if (board.hasLastMove() &&
                    ((board.lastMove().from.row == r && board.lastMove().from.col == c) ||
                     (board.lastMove().to.row == r && board.lastMove().to.col == c)))
                    bg = Color::GreenLight;
                if (isTarget) bg = isCapture ? Color::MagentaLight : Color::CyanLight;
                if (selected.row == r && selected.col == c) bg = Color::YellowLight;

                Element cell = text(content) | color(fg) | bgcolor(bg) | size(WIDTH, EQUAL, CELL_W);
                if (checkedKing.row == r && checkedKing.col == c)
                    cell = cell | bold | color(Color::RedLight);
                if (cursor.row == r && cursor.col == c)
                    cell = cell | underlined;
                cols.push_back(cell);
            }
            rows.push_back(hbox(std::move(cols)));
        }

        // Bottom labels: blank corner + file letters.
        Elements bottomLabels;
        bottomLabels.push_back(text(" ") | size(WIDTH, EQUAL, 2));
        for (int c = 0; c < 8; ++c)
            bottomLabels.push_back(text(std::string(1, char('a' + c))) | center | size(WIDTH, EQUAL, CELL_W));
        rows.push_back(hbox(std::move(bottomLabels)));

        std::string modeStr = (mode == Mode::PassAndPlay)
            ? "Pass & Play"
            : (mode == Mode::VsAI) ? "vs Stockfish" : "vs Online AI";

        Element boardEl = vbox(std::move(rows)) | border | center;

        // Move list panel (SAN), right of the board.
        Elements mlines;
        mlines.push_back(text(" Moves ") | bold | center);
        const size_t MAX_PLY = 12;
        size_t n = sans.size();
        size_t start = (n > MAX_PLY) ? n - MAX_PLY : 0;
        if (start > 0) mlines.push_back(text("  ...") | dim);
        if (n == 0) {
            mlines.push_back(text(" (no moves)") | dim);
        } else {
            // Numbering mirrors the PGN export: fullmove numbers derived from
            // the starting position (Black-to-move games number from that
            // fullmove; Black's moves carry "...").
            int firstNum = history.empty() ? 1 : history[0].board.fullmoveNumber();
            bool blackFirst =
                history.empty() ? false : (history[0].board.sideToMove() == Side::Black);
            auto plyNumber = [&](size_t i) -> int {
                if (!blackFirst) return firstNum + static_cast<int>(i / 2);
                return firstNum + static_cast<int>((i + 1) / 2);
            };
            for (size_t i = start; i < n;) {
                std::string line;
                bool isBlackMove = (i % 2 == 0) == blackFirst;
                if (!isBlackMove) {
                    // White move; append Black's reply on the same line.
                    line = std::to_string(plyNumber(i)) + ". " + sans[i];
                    ++i;
                    if (i < n) {
                        line += " " + sans[i];
                        ++i;
                    }
                } else {
                    // Black move (truncated scroll start, or a game that
                    // begins with Black to move).
                    line = std::to_string(plyNumber(i)) + "... " + sans[i];
                    ++i;
                }
                Element lineEl = text(line);
                if (i >= n) lineEl = lineEl | bold;  // current (last) move
                mlines.push_back(lineEl);
            }
        }
        // Width 18 keeps the longest realistic line ("100. Nxe5 Nxe5")
        // unclipped; board (28) + panel (18) still fits 80 columns.
        Element panel = vbox(std::move(mlines)) | border | size(WIDTH, EQUAL, 18);

        Element mainRow = hbox({boardEl, panel}) | center;

        // Status bar.
        Element footer;
        if (showMenu) {
            footer = text(statusMsg) | center | dim;
        } else if (gameOver) {
            footer = text(resultStr + "   [r] Rematch  [m] Menu  [u] Undo  [q] Quit") |
                     center | color(Color::RedLight) | bold;
        } else if (awaitingPromotion) {
            footer = text(statusMsg) | center | color(Color::YellowLight) | bold;
        } else {
            Element state;
            if (moveError) state = text(statusMsg) | color(Color::RedLight) | bold;
            else if (board.isCheck(stm)) state = text(statusMsg) | color(Color::YellowLight) | bold;
            else state = text(statusMsg) | dim;
            Element input = text(inputBuf + "_") | color(Color::CyanLight);
            // Two-line footer so nothing clips at the classic 80 columns.
            Element statusLine = hbox({
                text(" " + modeStr + " | Move " + std::to_string(board.fullmoveNumber()) + " | ") | dim,
                state,
                input,
            });
            Element hintLine =
                text(" [?]help  [u/U]undo  [l]FEN  [p]/[F]PGN/FEN  [r]eset  [s]resign  [q]uit") |
                dim;
            footer = vbox({statusLine, hintLine});
        }

        Elements content;
        content.push_back(text("♞ PlusaChess ♞") | bold | center | color(Color::YellowLight));
        content.push_back(separator());
        content.push_back(mainRow);
        if (gameOver)
            content.push_back(text(" GAME OVER: " + resultStr + " ") | bold |
                              color(Color::RedLight) | border | center);
        content.push_back(footer);
        return vbox(std::move(content)) | center;
    });

    auto component = CatchEvent(renderer, [&](Event event) {
        // --- Async AI results land here; the main thread applies them ------
        if (event == Event::Custom) {
            bool done = false;
            int phase = 0;
            std::string text, err;
            std::vector<llm::Model> models;
            {
                std::lock_guard<std::mutex> lk(ai->mtx);
                if (ai->done) {
                    done = true;
                    phase = ai->phase;
                    text = ai->text;
                    err = ai->err;
                    models = ai->models;
                    ai->done = false;
                    ai->text.clear();
                    ai->err.clear();
                    ai->models.clear();
                }
            }
            if (!done) return true;
            aiBusy = false;
            if (phase == 2) {
                // Catalog fetch: cache the good list, or fall back to it.
                if (!err.empty()) {
                    models = llm::loadCachedModels();
                    modelsCached = !models.empty();
                    if (models.empty()) {
                        statusMsg = "Model list failed: " + err;
                        moveError = true;
                        return true;
                    }
                } else {
                    modelsCached = false;
                    llm::saveCachedModels(models);  // best-effort
                }
                if (models.empty()) {
                    statusMsg = "Gateway listed no free models right now.";
                    moveError = true;
                    return true;
                }
                freeModels = std::move(models);
                modelSel = 0;
                modelScroll = 0;
                overlay = Overlay::ModelPick;
                return true;
            }
            // phase == 1: an LLM reply candidate (tool call, JSON, or raw
            // text). Untrusted — validate, one corrective retry, then pause.
            if (!err.empty()) {
                statusMsg = "Online AI error: " + err + " - [r] restart, [u] undo.";
                moveError = true;
                return true;
            }
            Move m{{-1, -1}, {-1, -1}};
            if (llm::extractUciMove(text, board.legalMoves(), m)) {
                llmAttempt = 0;
                commitMove(m);
                return true;
            }
            if (++llmAttempt < 2) {
                launchLLM(
                    kLlmSys,
                    "FEN: " + board.fullFen() +
                        "\nYour previous reply was not a legal move. Call make_move again"
                        " with exactly one move from: " +
                        llm::legalListUci(board.legalMoves()));
                return true;
            }
            llmAttempt = 0;
            statusMsg = "Online AI never produced a legal move - [r] restart, [u] undo.";
            moveError = true;
            return true;
        }
        // While a worker is in flight, swallow the keys that would race its
        // pending result (board/mode/history changes). Viewing, typed moves
        // (turn-gated anyway) and q stay live.
        if (aiBusy &&
            (event == Event::Character('r') || event == Event::Character('u') ||
             event == Event::Character('U') || event == Event::Character('l') ||
             event == Event::Character('s') || event == Event::Character('1') ||
             event == Event::Character('2') || event == Event::Character('3'))) {
            return true;
        }
        // --- Overlay open: it owns all input ------------------------------
        if (overlay != Overlay::None) {
            if (overlay == Overlay::LoadFen) {
                if (event == Event::Return) {
                    ChessBoard loaded;  // validate on a copy; keep board on failure
                    if (loaded.setFen(fenBuf)) {
                        board = loaded;
                        posHistory.clear();
                        sans.clear();
                        history.clear();
                        histPos = 0;
                        gameOver = false;
                        resultStr.clear();
                        resultTag = "*";
                        selected = {-1, -1};
                        cursor = {6, 4};
                        legalTargets.clear();
                        inputBuf.clear();
                        moveError = false;
                        recordPosition();
                        history.push_back(snapshotNow());
                        overlay = Overlay::None;
                        // A loaded position can be check/mate/draw already.
                        postMoveStatus();
                        if (!gameOver) {
                            statusMsg += " (FEN loaded)";
                            // Vs AI with Black to move: let the AI reply,
                            // otherwise the game would wait on nobody.
                            maybeAI();
                        }
                    } else {
                        statusMsg = "Invalid FEN.";
                        moveError = true;
                    }
                    return true;
                }
                if (event == Event::Escape) {
                    overlay = Overlay::None;
                    statusMsg = "FEN load cancelled.";
                    moveError = false;
                    return true;
                }
                if (event == Event::Backspace) {
                    if (!fenBuf.empty()) fenBuf.pop_back();
                    moveError = false;
                    return true;
                }
                if (event.is_character()) {
                    char ch = event.character()[0];
                    if (ch == 127 || ch == 8) {  // backspace fallback
                        if (!fenBuf.empty()) fenBuf.pop_back();
                        return true;
                    }
                    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                        (ch >= '0' && ch <= '9') || ch == '/' || ch == '-' ||
                        ch == ' ' || ch == '+') {
                        if (fenBuf.size() < 128) fenBuf += ch;
                        moveError = false;
                    }
                    return true;
                }
                return true;  // swallow other keys while loading
            }
            if (overlay == Overlay::ModelPick) {
                const int count = static_cast<int>(freeModels.size());
                if (event == Event::ArrowUp || event == Event::Character('k')) {
                    if (modelSel > 0) --modelSel;
                    return true;
                }
                if (event == Event::ArrowDown || event == Event::Character('j')) {
                    if (modelSel + 1 < count) ++modelSel;
                    return true;
                }
                if (event == Event::PageUp) {
                    modelSel = modelSel - 14 > 0 ? modelSel - 14 : 0;
                    return true;
                }
                if (event == Event::PageDown) {
                    modelSel = modelSel + 14 < count - 1 ? modelSel + 14 : count - 1;
                    return true;
                }
                if (event == Event::Return && count > 0) {
                    pickedModel = freeModels[modelSel].id;
                    mode = Mode::VsOnline;
                    overlay = Overlay::None;
                    startNewGame();
                    return true;
                }
                if (event == Event::Escape) {
                    overlay = Overlay::None;
                    showMenu = true;
                    statusMsg = kMenuMsg;
                    return true;
                }
                return true;  // swallow the rest while picking
            }
            if ((overlay == Overlay::Pgn || overlay == Overlay::Fen) &&
                event == Event::Character('c')) {
                copyHint = llm::exportText(
                    overlay == Overlay::Pgn ? "last.pgn" : "last.fen",
                    overlay == Overlay::Pgn ? buildPgnDoc() : board.fullFen());
                return true;  // stay open; the hint line shows the result
            }
            // Help / PGN / FEN: any key closes the overlay.
            overlay = Overlay::None;
            return true;
        }

        // Quit (blocked while a promotion choice is pending).
        if (event == Event::Character('q') && !awaitingPromotion) {
            screen.ExitLoopClosure()();
            return true;
        }

        // --- Mode menu -----------------------------------------------------
        if (showMenu) {
            if (event == Event::Character('1')) {
                mode = Mode::PassAndPlay;
                startNewGame();
                return true;
            }
            if (event == Event::Character('2')) {
                mode = Mode::VsAI;
                startNewGame();
                return true;
            }
            if (event == Event::Character('3')) {
                if (curlExe.empty()) {
                    statusMsg = "curl not found - needed for the online AI.";
                    moveError = true;
                    return true;
                }
                if (aiBusy) return true;  // a fetch or move is already in flight
                launchFetch();
                return true;
            }
            return false;
        }

        // --- Promotion choice (only these keys may act) --------------------
        if (awaitingPromotion) {
            PieceType choice = PieceType::Empty;
            if (event == Event::Character('q')) choice = PieceType::Queen;
            else if (event == Event::Character('r')) choice = PieceType::Rook;
            else if (event == Event::Character('b')) choice = PieceType::Bishop;
            else if (event == Event::Character('n')) choice = PieceType::Knight;
            if (choice != PieceType::Empty) {
                pendingPromotion.promotion = choice;
                awaitingPromotion = false;
                commitMove(pendingPromotion);
                maybeAI();
                return true;
            }
            if (event == Event::Escape) {  // cancel promotion
                awaitingPromotion = false;
                inputBuf.clear();
                statusMsg = "Promotion cancelled.";
                moveError = false;
                return true;
            }
            return true;  // swallow everything else during promotion
        }

        // --- Info overlays & history (also work on game over) --------------
        if (event == Event::Character('?') || event == Event::F1) {
            overlay = Overlay::Help;
            return true;
        }
        if (event == Event::Character('p')) { copyHint.clear(); overlay = Overlay::Pgn; return true; }
        if (event == Event::Character('F')) { copyHint.clear(); overlay = Overlay::Fen; return true; }
        if (event == Event::Character('l')) { fenBuf.clear(); overlay = Overlay::LoadFen; return true; }
        if (event == Event::Character('u')) { undo(); return true; }
        if (event == Event::Character('U')) { redo(); return true; }

        // --- Game over ------------------------------------------------------
        if (gameOver) {
            if (event == Event::Character('r')) { startNewGame(); return true; }
            if (event == Event::Character('m')) {
                showMenu = true;
                statusMsg = kMenuMsg;
                return true;
            }
            return false;
        }

        // --- In-game commands ------------------------------------------------
        if (event == Event::Character('r')) { startNewGame(); return true; }
        // Resign: current side concedes, board resets, back to the mode menu.
        if (event == Event::Character('s')) {
            resetGameState();
            showMenu = true;
            statusMsg = std::string("Game resigned. ") + kMenuMsg;
            return true;
        }

        // --- Cursor movement (switches to cursor input, drops typed move) ---
        if (event == Event::ArrowLeft) {
            if (cursor.col > 0) cursor.col--;
            inputBuf.clear();
            moveError = false;
            return true;
        }
        if (event == Event::ArrowRight) {
            if (cursor.col < 7) cursor.col++;
            inputBuf.clear();
            moveError = false;
            return true;
        }
        if (event == Event::ArrowUp) {
            if (cursor.row > 0) cursor.row--;
            inputBuf.clear();
            moveError = false;
            return true;
        }
        if (event == Event::ArrowDown) {
            if (cursor.row < 7) cursor.row++;
            inputBuf.clear();
            moveError = false;
            return true;
        }

        // --- Enter: submit typed move, or act on the cursor square ---------
        // Enter arrives as Event::Return (not a '\n' character).
        if (event == Event::Return) {
            if (!inputBuf.empty()) {
                Move m;
                if (board.parseMove(inputBuf, m)) {
                    // A pawn reaching the last rank needs a piece choice first.
                    if (m.promotion != PieceType::Empty) {
                        awaitingPromotion = true;
                        pendingPromotion = m;
                        statusMsg = "Promote pawn: [q] Queen  [r] Rook  [b] Bishop  [n] Knight";
                        moveError = false;
                    } else {
                        commitMove(m);
                        maybeAI();
                    }
                } else {
                    statusMsg = "Illegal move: " + inputBuf + " (e.g. e2e4).";
                    moveError = true;
                    inputBuf.clear();
                }
                return true;
            }
            auto isOwnPiece = [&](Square sq) {
                Piece p = board.at(sq);
                return p.type != PieceType::Empty && p.color == board.sideToMove();
            };
            if (selected.row >= 0) {
                if (cursor == selected) {  // deselect
                    selected = {-1, -1};
                    legalTargets.clear();
                    statusMsg = turnStatus();
                    moveError = false;
                    return true;
                }
                if (tryCursorMove()) return true;
                if (isOwnPiece(cursor)) { selectPiece(cursor); return true; }
                statusMsg = "Not a legal move.";
                moveError = true;
                return true;
            }
            if (isOwnPiece(cursor)) { selectPiece(cursor); return true; }
            statusMsg = "Cursor on one of your pieces (" +
                        sideName(board.sideToMove()) + " to move).";
            moveError = false;
            return true;
        }

        // Backspace: Event::Backspace on most terminals, raw 127/8 on others.
        if (event == Event::Backspace) {
            if (!inputBuf.empty()) inputBuf.pop_back();
            moveError = false;
            return true;
        }

        // Escape clears selection and typed input.
        if (event == Event::Escape) {
            selected = {-1, -1};
            legalTargets.clear();
            inputBuf.clear();
            moveError = false;
            statusMsg = turnStatus();
            return true;
        }

        if (event.is_character()) {
            char ch = event.character()[0];
            if (ch == 127 || ch == 8) {  // backspace fallback
                if (!inputBuf.empty()) inputBuf.pop_back();
                moveError = false;
                return true;
            }
            if ((ch >= 'a' && ch <= 'h') || (ch >= '1' && ch <= '8')) {
                if (inputBuf.size() < 4) inputBuf += ch;
                moveError = false;
                return true;
            }
        }
        return false;
    });

    screen.Loop(component);
    // Close the worker-post gate before the screen can die: a late worker
    // sees loopOpen == false and never touches a destroyed screen.
    {
        std::lock_guard<std::mutex> lk(ai->mtx);
        ai->loopOpen = false;
    }
    return 0;
}