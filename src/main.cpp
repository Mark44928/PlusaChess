#include "ftxui.hpp"

#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "analysis.h"
#include "bots.h"
#include "challenges.h"
#include "coaches.h"
#include "openings.h"
#include "puzzles.h"
#include "chess.h"
#include "llm.h"
#include "timecontrol.h"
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

constexpr int CELL_W = 5;  // one board cell's rendered width

// Spinner frames for busy statuses (braille dots; the board glyphs already
// prove the font coverage on Termux).
std::string spinGlyph(int frame) {
    static const char* const kSpin[] = {"⠋", "⠙", "⠹", "⠸", "⠼",
                                        "⠴", "⠦", "⠧", "⠇", "⠏"};
    return kSpin[frame % 10];
}

// Named opponents live in bots.h (Fib .. Nox); Settings [d] cycles them.

// Hint search budget (key H): a wider search than a normal engine move, so
// the suggested move is worth trusting even against weak bots.
constexpr int kHintMoveTimeMs = 800;

// Analysis search budget (key A): depth cap plus a per-position movetime
// cap, so a full-game review bounds its own wall time on slow devices.
constexpr int kAnalysisDepth = 10;
constexpr int kAnalysisPlyMs = 1200;

std::string sideName(Side s) { return s == Side::White ? "White" : "Black"; }

// Terminal cell width of app-generated strings (UTF-8 code points; braille
// spinner glyphs count as one). shortcut: wide CJK glyphs count as one cell
// too - all strings here are ASCII or the spinner, so it never matters.
size_t textWidth(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++n;
    return n;
}

// Truncate a UTF-8 string to at most `cols` cells, marking the cut with "...".
std::string truncText(const std::string& s, size_t cols) {
    if (textWidth(s) <= cols) return s;
    if (cols <= 3) return std::string(cols, '.');
    std::string out;
    size_t used = 0;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
        if (i + len > s.size() || used + 1 > cols - 3) break;
        out.append(s, i, len);
        i += len;
        ++used;
    }
    return out + "...";
}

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
    "Move a piece (arrows are the easy way)\n"
    "  Arrows  cursor (white block)    Enter  select / move / submit\n"
    "  a-h,1-8 type e2e4               Backspace edit   Esc clear\n"
    "  Promotion: [q] Queen [r] Rook [b] Bishop [n] Knight\n"
    "\n"
    "Game\n"
    "  A analyse (a on game over)   H hint (Stockfish suggestion)\n"
    "  C coach on/off (live Stockfish move feedback in Play/Bot)\n"
    "  u/U undo/redo   l FEN   p/F PGN/FEN (c copies)   r restart\n"
    "  s resign (menu: s = Settings)   v flip   t theme\n"
    "  m menu (game over)   q quit (asks mid-game)   ? or F1 this help\n"
    "\n"
    "Overlays: j/k up/down, PgUp/PgDn scroll, Esc closes (any key\n"
    "closes help/PGN/FEN). Settings keys: [t] theme, [v] flip (Play\n"
    "on Person), [c] side (White/Black), [C] coach, [k] coach persona,\n"
    "[o] time control; [Esc] or any other key closes\n"
    "\n"
    "Board colors\n"
    "  White block cursor   Yellow selected   Cyan dot target\n"
    "  Red king in check    last move / capture tints follow the theme\n";

const char* const kMenuMsg =
    "Select: [1] Person [2] Bot [3] Blindfold [4] Battle [5] Puzzles [6] Learn";

// Randomized menu tips (kMenuMsg's second footer line).
const char* const kTips[] = {
    "Arrows + Enter are the easy way to move - no typing.",
    "Press ? or F1 for help, anytime.",
    "Undo with u, redo with U.",
    "Press A after a game for a Chess.com-style review.",
    "Press t to change the board theme.",
    "Press v to flip the board in Play on Person.",
    "Blindfold mode [3]: imagine the board, type your moves.",
    "Type e2e4-style moves and press Enter.",
    "The analysis board preview follows your selection.",
    "Load any position with l; export PGN with p.",
    "Press s at the menu for settings: board themes and flip.",
    "Press H for a Stockfish hint on your turn.",
    "[d] at the menu picks the bot (Fib 0 Elo .. Nox max).",
    "Menu s: c switches playing White or Black vs the bot.",
    "[4] Battle: pick two opponents and watch them play.",
    "[5] Puzzles: 64 tactics, mates and endgames, Easy/Medium/Hard.",
    "[6] Learn: 18 guided challenges across Basics, Tactics, Endgames.",
    "Press C for live Coach feedback on your moves.",
};
constexpr int kTipCount = 18;

// Board themes: square pair plus the two highlight colors that must never
// match the squares (cursor white and check red are universal).
struct BoardTheme {
    const char* name;
    Color light, dark;
    Color lastMove, capture;
};
// Board themes: square pair plus the two highlight colors that must never
// match the squares (cursor white and check red are universal). Function-
// local static on purpose: Color::RGB queries the terminal's color support,
// which is only safe to do at runtime - and it downgrades to 256/16 there.
constexpr int kThemeCount = 7;
const BoardTheme& themeAt(int i) {
    static const BoardTheme kThemes[kThemeCount] = {
        {"Blue",   Color::BlueLight,    Color::Blue,    Color::GreenLight, Color::MagentaLight},
        {"Green",  Color::GreenLight,   Color::Green,   Color::GrayLight,  Color::MagentaLight},
        {"Purple", Color::MagentaLight, Color::Magenta, Color::GreenLight, Color::RedLight},
        {"Wood",   Color::RGB(196, 164, 120), Color::RGB(144, 104, 72),
         Color::GreenLight, Color::MagentaLight},
        {"Ocean",  Color::RGB(120, 150, 175), Color::RGB(70, 95, 120),
         Color::GrayLight, Color::RedLight},
        {"Slate",  Color::RGB(130, 138, 148), Color::RGB(80, 86, 96),
         Color::GreenLight, Color::MagentaLight},
        {"Night",  Color::RGB(110, 100, 150), Color::RGB(65, 58, 95),
         Color::GrayLight, Color::MagentaLight},
    };
    return kThemes[i % kThemeCount];
}

// The chosen settings persist across sessions in ~/.config/plusachess
// (one small int file per setting: theme.txt, bot.txt, side.txt).
std::string settingPath(const char* file) {
    const char* home = std::getenv("HOME");
    if (!home || !*home) return {};
    return std::string(home) + "/.config/plusachess/" + file;
}

int loadSettingInt(const char* file, int fallback, int count) {
    const std::string p = settingPath(file);
    if (p.empty()) return fallback;
    FILE* f = std::fopen(p.c_str(), "r");
    if (!f) return fallback;
    int v = -1;
    if (std::fscanf(f, "%d", &v) != 1) v = -1;
    std::fclose(f);
    return (v >= 0 && v < count) ? v : fallback;
}

void saveSettingInt(const char* file, int value) {
    const std::string p = settingPath(file);
    if (p.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(p).parent_path(), ec);
    if (ec) return;
    if (FILE* f = std::fopen(p.c_str(), "w")) {
        std::fprintf(f, "%d\n", value);
        std::fclose(f);
    }
}

int loadTheme() { return loadSettingInt("theme.txt", 0, kThemeCount); }
void saveTheme(int idx) { saveSettingInt("theme.txt", idx); }
int loadBot() { return loadSettingInt("bot.txt", kDefaultBot, kBotCount); }
void saveBot(int idx) { saveSettingInt("bot.txt", idx); }
int loadSide() { return loadSettingInt("side.txt", 0, 2); }  // 0 = White, 1 = Black
void saveSide(int idx) { saveSettingInt("side.txt", idx); }
int loadTimeControlIdx() {
    return loadSettingInt("time.txt", kDefaultTimeControl, timeControlCount());
}
void saveTimeControlIdx(int idx) { saveSettingInt("time.txt", idx); }

// Format a chess clock as M:SS, or M:SS.t under ten seconds.
std::string formatClockMs(int ms) {
    if (ms < 0) ms = 0;
    int totalSec = ms / 1000;
    int m = totalSec / 60;
    int s = totalSec % 60;
    char buf[32];
    if (ms <= 9999) {
        std::snprintf(buf, sizeof buf, "%d:%02d.%d", m, s, (ms % 1000) / 100);
    } else {
        std::snprintf(buf, sizeof buf, "%d:%02d", m, s);
    }
    return buf;
}
void saveSolvedMask(unsigned long long v);
unsigned long long loadSolvedMask() {
    const std::string p = settingPath("puzzles.txt");
    if (p.empty()) return 0;
    FILE* f = std::fopen(p.c_str(), "r");
    if (!f) return 0;
    char line[128] = {0};
    unsigned long long v = 0;
    bool migrated = false;
    if (std::fgets(line, sizeof line, f)) {
        if (std::sscanf(line, "v2 %llu", &v) == 1) {
            migrated = true;
        } else if (std::sscanf(line, "%llu", &v) != 1) {
            v = 0;
        }
    }
    std::fclose(f);
    if (!migrated) {
        unsigned long long mapped = 0;
        for (int i = 0; i < kPuzzleCount && i < 64; ++i)
            if (v & (1ULL << i)) mapped |= (1ULL << kPuzzleOldToNew[i]);
        v = mapped;
        saveSolvedMask(v);
    }
    return v;
}
void saveSolvedMask(unsigned long long v) {
    const std::string p = settingPath("puzzles.txt");
    if (p.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(p).parent_path(), ec);
    if (ec) return;
    if (FILE* f = std::fopen(p.c_str(), "w")) {
        std::fprintf(f, "v2 %llu\n", v);
        std::fclose(f);
    }
}
unsigned long long loadLearnMask() {
    const std::string p = settingPath("learn.txt");
    if (p.empty()) return 0;
    FILE* f = std::fopen(p.c_str(), "r");
    if (!f) return 0;
    unsigned long long v = 0;
    if (std::fscanf(f, "%llu", &v) != 1) v = 0;
    std::fclose(f);
    return v;
}
void saveLearnMask(unsigned long long v) {
    const std::string p = settingPath("learn.txt");
    if (p.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(p).parent_path(), ec);
    if (ec) return;
    if (FILE* f = std::fopen(p.c_str(), "w")) {
        std::fprintf(f, "%llu\n", v);
        std::fclose(f);
    }
}
int loadCoach() { return loadSettingInt("coach.txt", 0, 2); }
void saveCoach(int v) { saveSettingInt("coach.txt", v); }
int loadCoachIdx() { return loadSettingInt("coachpersona.txt", kDefaultCoach, kCoachCount); }
void saveCoachIdx(int idx) { saveSettingInt("coachpersona.txt", idx); }

// ── Bot persona helpers ──────────────────────────────────────────────────
// SAN comparison ignores check/mate marks so book lines stay stable.
std::string normSan(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s)
        if (c != '+' && c != '#' && c != '!' && c != '?') out.push_back(c);
    return out;
}

int pieceValue(PieceType t) {
    switch (t) {
        case PieceType::Pawn: return 1;
        case PieceType::Knight:
        case PieceType::Bishop: return 3;
        case PieceType::Rook: return 5;
        case PieceType::Queen: return 9;
        default: return 0;
    }
}

int materialFor(const ChessBoard& b, Side me) {
    int score = 0;
    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            Piece p = b.at({r, c});
            if (p.type == PieceType::Empty) continue;
            int v = pieceValue(p.type);
            score += (p.color == me) ? v : -v;
        }
    }
    return score;
}

// "Blunder" means leave material hanging (or miss mate) rather than hoping a
// random legal move happens to be bad. alwaysWorst is Fib's whole personality;
// weaker ladder bots pick randomly from the bottom 30% of scored moves.
Move pickBlunderMove(const ChessBoard& board, const std::vector<Move>& legal,
                     std::mt19937& rng, bool alwaysWorst) {
    if (legal.empty()) return Move{{-1, -1}, {-1, -1}};
    struct Scored {
        int score;
        size_t idx;
    };
    const Side me = board.sideToMove();
    std::vector<Scored> scored;
    scored.reserve(legal.size());
    for (size_t i = 0; i < legal.size(); ++i) {
        ChessBoard next = board;
        next.makeMove(legal[i]);
        int score = materialFor(next, me);
        if (next.isCheckmate(next.sideToMove())) {
            score += 1000;  // don't accidentally deliver mate when told to blunder
        } else {
            int bestCapture = 0;
            for (const Move& reply : next.legalMoves()) {
                Piece cap = next.at(reply.to);
                int v = pieceValue(cap.type);
                if (reply.enPassant && v == 0) v = 1;
                if (v > bestCapture) bestCapture = v;
            }
            score -= bestCapture;
        }
        scored.push_back({score, i});
    }
    std::stable_sort(scored.begin(), scored.end(),
                     [](const Scored& a, const Scored& b) { return a.score < b.score; });
    if (alwaysWorst) {
        size_t end = 1;
        while (end < scored.size() && scored[end].score == scored[0].score) ++end;
        std::uniform_int_distribution<size_t> pick(0, end - 1);
        return legal[scored[pick(rng)].idx];
    }
    size_t pool = std::max<size_t>(1, (scored.size() + 2) / 3);
    std::uniform_int_distribution<size_t> pick(0, pool - 1);
    return legal[scored[pick(rng)].idx];
}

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
                << "Modes: [1] play on person  [2] play a bot (Fib..Nox; engine via "
                << "'make engine' or any stockfish on PATH)  "
                << "[3] blindfold (board hidden, type moves; same bot roster)\n"
                << "[4] battle - pick two opponents (bot / Stockfish) and watch\n"
                << "[5] puzzles - 64 tactics, mates and endgames\n"
                << "[6] learn - 18 guided challenges (Basics, Tactics, Endgames)\n"
                << "  C coach on/off - live Stockfish move feedback\n"
                << "  Settings: k cycles the coach persona (Nora, Blaze, Professor Owl, Rook, Nibbles)\n"
                << "\n"
                << "In game:\n"
                << "  Arrows + Enter    the easy way: select a piece, move to a marked square\n"
                << "  a-h, 1-8 + Enter  type moves like e2e4\n"
                << "  u / U             undo / redo\n"
                << "  l                 load a FEN position\n"
                << "  p / F             show PGN / FEN (c copies & closes)\n"
                << "  A / a (game over)  analyse the game (Stockfish review)\n"
                << "  H                 hint: Stockfish's suggestion for this position\n"
                << "  v                 flip board (Play on Person)\n"
                << "  t                 cycle board theme\n"
                << "  s                 resign (menu: s opens settings)\n"
                << "  m                 back to the menu (on game over)\n"
                << "  j/k, PgUp/PgDn    browse the analysis lists\n"
                << "  ? or F1           help     r restart   q quit (asks mid-game)\n"
                << "\n"
                << "At the menu: [d] picks the bot (Fib 0 / Jake 100 / Kram 200 / Gux\n"
                << "  500 / Rokid 1000 / Mastas 1500 / Hetras 2000 Elo / Nox max).\n"
                << "Settings (s at the menu): [t] theme, [v] flip, [c] play as White/Black\n"
                << "  vs the bot, [o] time control (Off, 1+0 .. 30+0); [Esc] or any other key closes.\n";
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
    // Keyboard-only play: no mouse capture, so terminals keep their normal
    // mouse behavior (text selection) and no click events ever arrive.
    screen.TrackMouse(false);

    enum class Mode { PassAndPlay, VsAI, Battle, Puzzle, Learn };
    enum class Overlay { None, Help, Pgn, Fen, LoadFen, BotPick, Analysis, Settings, BattlePick, PuzzlePick, LearnPick };
    Mode mode = Mode::PassAndPlay;
    Overlay overlay = Overlay::None;
    std::string fenBuf;  // FEN being typed/pasted in the Load-FEN overlay
    // Stockfish bridge state (see src/uci.h): the engine IS the vs-AI
    // opponent. Found via $PLUSACHESS_STOCKFISH, PATH, or the bundled
    // engines/<platform>/ copy ('make engine'). A missing engine bounces
    // mode [2] back to the menu; Play on Person never needs it.
    const std::string stockfishExe = findStockfish();
    Stockfish engine;  // RAII: stopped when main returns
    int botSel = 0;      // bot picker selection at the mode menu ([d])
    int botScroll = 0;
    // Battle mode: two opponents play themselves (watch mode). Each side is
    // one of a roster bot (kind 0) or raw Stockfish (kind 1).
    struct BOpp { int kind = 0; int botIdx = 0; };
    BOpp battleWhite, battleBlack;
    int battleSelW = 0, battleSelB = 1;  // picker entries: bots, then Stockfish
    int battleSide = 0;                  // 0 White, 1 Black
    int battleScroll = 0;
    bool pendingBattle = false;
    bool battleAbort = false;            // [s] stop cancels the in-flight reply
    std::function<void()> battleStart;   // assigned once the battle lambdas exist
    int puzzleIdx = 0;
    int puzzleSel = 0;
    int puzzleScroll = 0;
    int puzzleStep = 0;
    bool puzzlePlayback = false;
    bool pendingPuzzle = false;
    unsigned long long puzzleSolved = loadSolvedMask();
    // Learn Challenges: guided course with progressive hints + explanation.
    int learnIdx = 0;
    int learnSel = 0;
    int learnScroll = 0;
    int learnStep = 0;
    int learnHintsShown = 0;
    bool learnPlayback = false;
    bool pendingLearn = false;
    unsigned long long learnSolved = loadLearnMask();
    // Coach: live Stockfish verdict after each human move (persisted).
    bool coachOn = loadCoach() != 0;
    int coachIdx = loadCoachIdx();  // persona: look + voice for the verdicts
    std::string coachMsg;
    std::string statusMsg = kMenuMsg;
    std::string inputBuf;
    bool showMenu = true;
    int menuSel = 0;  // highlighted row on the Chess.com-style home screen
    // Piece inventory at the start of the game for captured-material display
    // ([Side][PieceType]); set on every reset / position load, undo-safe.
    int baseCounts[2][7] = {};
    Square cursor{6, 4};  // starts on e2
    Square selected{-1, -1};
    std::vector<Square> legalTargets;  // destinations for the selected piece
    bool boardFlipped = false;  // Play on Person: Black at the bottom
    bool pppRotate = true;
    int themeIdx = loadTheme();  // persisted board theme (~/.config/plusachess)
    int timeIdx = loadTimeControlIdx();  // persisted clock preset (time.txt)
    bool clockOn = false;                // chess clock running for this game
    int clockMs[2] = {0, 0};             // remaining ms, [0] White [1] Black
    int clockIncMs = 0;
    std::chrono::steady_clock::time_point clockAt{};
    int botIdx = loadBot();  // named opponent (Fib .. Nox)
    Side humanSide = loadSide() == 1 ? Side::Black : Side::White;  // vs the bot
    bool blind = false;         // blindfold: board hidden, typed moves only
    std::string tipMsg;         // randomized menu tip
    int lastTip = -1;
    auto refreshTip = [&]() {
        std::random_device rd;
        int idx = static_cast<int>(rd() % kTipCount);
        if (idx == lastTip) idx = (idx + 1) % kTipCount;  // never repeat
        lastTip = idx;
        tipMsg = kTips[idx];
    };
    refreshTip();
    bool gameOver = false;
    std::string resultStr;
    std::string resultTag = "*";
    bool moveError = false;  // show last status in red (wrong/incomplete move)
    bool confirmQuit = false;  // first q arms the mid-game quit confirmation
    std::map<std::string, int> posHistory;  // repetition counting (FIDE 9.2)
    std::vector<std::string> sans;          // moves played, in SAN
    std::vector<Snapshot> history;          // history[0] = position at game start
    size_t histPos = 0;                     // index of the snapshot on display
    bool awaitingPromotion = false;         // human pawn reached last rank
    Move pendingPromotion;                  // the move awaiting a piece choice

    // --- Async worker -------------------------------------------------------
    // Slow calls (a game analysis search, a clipboard handoff) run on a
    // detached worker so the TUI keeps rendering a "thinking" status instead
    // of looking hung. Protocol: the worker captures value copies plus the
    // shared heap state (never the board, never main's stack), writes its
    // result under the mutex, and posts a Custom wake-up event only while
    // loopOpen. main closes loopOpen right after screen.Loop returns and
    // before the screen can die, so a late worker never touches a destroyed
    // screen. Results are always applied on the main thread.
    struct AIState {
        std::mutex mtx;
        bool loopOpen = true;
        std::atomic<bool> busy{false};  // a worker or deferred think is in flight
        bool done = false;
        int phase = 0;  // 3 = game analysis, 4 = clipboard handoff
        std::string text;
        std::string err;
        std::string progress;              // analysis status ticks
        std::vector<analysis::Ply> plies;  // analysis result payload
        std::vector<std::string> fens;     // fens[i] = position before move i
        analysis::Summary summary;
        std::string spark;
        std::string coach;  // analysis engine summary line (deterministic)
    };
    auto ai = std::make_shared<AIState>();
    // Coach worker: its own engine/thread so move feedback never blocks or
    // races the game-analysis / bot workers. One request in flight; if a
    // move arrives meanwhile the latest is queued and run when the worker
    // frees up.
    struct CoachState {
        std::mutex mtx;
        bool loopOpen = true;
        std::atomic<bool> busy{false};
        bool done = false;
        int seq = 0;
        std::string postFen;
        std::string verdict;  // e.g. "Mistake"
        std::string line;     // display text
    };
    auto coach = std::make_shared<CoachState>();
    struct CoachJob {
        bool pending = false;
        std::string preFen, postFen, playedUci, playedSan;
        bool moverWhite = true;
    };
    auto coachJob = std::make_shared<CoachJob>();
    std::function<void()> launchCoach;
    int spinFrame = 0;       // heartbeat frame for the busy spinner
    bool pendingAi = false;  // VsAI think deferred one frame so its status renders
    bool pendingHint = false;  // hint search deferred one frame (key H)

    // 300 ms heartbeat: posts Custom events while the busy flag is up so the
    // spinner animates instead of the status line sitting still. Exits itself
    // when the flag clears or the loop closes (loopOpen protocol).
    auto startHeartbeat = [&]() {
        std::thread([ai, coach, screenPtr = &screen] {
            while (true) {
                std::this_thread::sleep_for(std::chrono::milliseconds(300));
                std::lock_guard<std::mutex> lk(ai->mtx);
                if (!ai->loopOpen || (!ai->busy.load() && !coach->busy.load())) return;
                screenPtr->PostEvent(Event::Custom);
            }
        }).detach();
    };
    std::string copyHint;  // game-over banner copy result (current game over only)
    std::string botChat;   // Chess.com-style chat line from the bot (vs-bot games)
    // Game-analysis overlay state (key A): the worker fills these, the
    // overlay renders them; selection/scroll mirror the ModelPick pattern.
    std::vector<analysis::Ply> analysisPlies;
    std::vector<std::string> analysisFens;  // position before each analysed move
    analysis::Summary analysisSummary;
    std::string analysisSpark;
    std::string analysisCoach;  // chess.com-style one-line summary
    int analysisSel = 0;
    int analysisScroll = 0;

    // Export PGN/FEN to the clipboard (c in the PGN/FEN overlay). The file
    // write is instant; termux-clipboard-set can take seconds to wake
    // Termux:API, so it runs on a worker with the busy spinner — feedback
    // shows immediately and the TUI stays responsive. The result lands in
    // the Custom handler (phase 4), never by blocking the event loop.
    auto launchCopy = [&](const std::string& filename, const std::string& text,
                          const std::string& what) {
        std::string path, err;
        if (!llm::saveExport(filename, text, path, err)) {
            copyHint = err;
            statusMsg = err;
            moveError = true;
            overlay = Overlay::None;
            return;
        }
        copyHint.clear();
        overlay = Overlay::None;  // the result is reported below, no ESC needed
        ai->busy = true;
        ai->phase = 4;
        startHeartbeat();
        statusMsg = "Copying " + what + " to clipboard...";
        moveError = false;
        std::thread([ai, screenPtr = &screen, path] {
            const bool ok = llm::copyToClipboard(path);
            std::lock_guard<std::mutex> lk(ai->mtx);
            ai->done = true;
            ai->phase = 4;
            ai->text = ok ? std::string("copied to clipboard")
                          : ("saved: " + llm::shortPath(path));
            if (ai->loopOpen) screenPtr->PostEvent(Event::Custom);
        }).detach();
    };

    // Launch the game-analysis worker. Captures every position FEN by value
    // (history[i].board = the position after i moves) plus the SANs and the
    // first mover; the worker runs its OWN Stockfish instance over private
    // board copies and never touches the live game. Progress ticks keep the
    // status line alive; ai->busy gates the racing keys meanwhile.
    auto launchAnalysis = [&]() {
        std::vector<std::string> fens;
        fens.reserve(history.size());
        for (const auto& s : history) fens.push_back(s.board.fullFen());
        const bool firstWhite =
            history.empty() || history[0].board.sideToMove() == Side::White;
        const int firstNum = history.empty() ? 1 : history[0].board.fullmoveNumber();
        std::vector<std::string> moveSans = sans;
        ai->busy = true;
        ai->phase = 3;  // set at launch: progress ticks are routed by phase
        startHeartbeat();
        statusMsg = "Analyzing the game...";
        moveError = false;
        std::thread([ai, screenPtr = &screen, stockfishExe, fens, moveSans, firstWhite, firstNum] {
            std::vector<analysis::Ply> plies;
            std::string spark, err;
            int moveNum = firstNum;  // PGN numbering: advances after Black
            Stockfish eng;  // the worker's own engine instance
            if (!eng.start(stockfishExe)) {
                err = "Stockfish failed to start - run 'make engine'";
            } else {
                for (size_t i = 0;
                     i < moveSans.size() && i + 1 < fens.size(); ++i) {
                    const bool moverWhite = (static_cast<int>(i) % 2 == 0) == firstWhite;
                    AnalyseResult before, after;
                    if (!eng.analyse(fens[i], kAnalysisDepth, kAnalysisPlyMs, before) ||
                        !eng.analyse(fens[i + 1], kAnalysisDepth, kAnalysisPlyMs, after)) {
                        err = "engine stalled at move " + std::to_string(i / 2 + 1);
                        break;
                    }
                    analysis::Ply p;
                    p.san = moveSans[i];
                    p.moverWhite = moverWhite;
                    p.phase = analysis::phaseOfFen(fens[i]);
                    p.label = moverWhite ? std::to_string(moveNum) + ". "
                                         : std::to_string(moveNum) + "... ";
                    if (!moverWhite) ++moveNum;
                    // Best-move SAN through a private board copy.
                    ChessBoard lb;
                    Move bm{{-1, -1}, {-1, -1}};
                    if (lb.setFen(fens[i]) &&
                        matchUciMove(before.bestmove, lb.legalMoves(), bm))
                        p.bestSan = lb.moveToSan(bm);
                    const bool playedBest = !p.bestSan.empty() && p.bestSan == p.san;
                    // UCI scores are SIDE-TO-MOVE relative; record whose
                    // turn each searched position had and let analysis.h
                    // normalize. before's stm is the mover, after's the
                    // opponent.
                    analysis::Eval evB, evA;
                    evB.cp = before.cp;
                    evB.mate = before.mate;
                    evB.isMate = before.isMate;
                    evB.stmIsWhite = moverWhite;
                    evA.cp = after.cp;
                    evA.mate = after.mate;
                    evA.isMate = after.isMate;
                    evA.stmIsWhite = !moverWhite;
                    const double epLoss = analysis::expectedPoints(evB, moverWhite) -
                                          analysis::expectedPoints(evA, moverWhite);
                    p.winBefore = analysis::moverWinPercent(evB, moverWhite);
                    p.winAfter = analysis::moverWinPercent(evA, moverWhite);
                    p.accuracy = analysis::moveAccuracy(p.winBefore, p.winAfter);
                    const int wB = analysis::evalToCp(evB);  // White-relative
                    const int wA = analysis::evalToCp(evA);
                    const int rawLoss = moverWhite ? wB - wA : wA - wB;
                    // An incomplete search can "improve" the eval after the
                    // move; ACPL is a loss average, so floor it at zero.
                    p.lossCp = rawLoss > 0 ? rawLoss : 0;
                    p.verdict = analysis::classifyMove(playedBest, epLoss, evB, evA);
                    // Display eval: White-relative, pawn or mate form.
                    if (evA.isMate && evA.mate == 0) {
                        p.evalStr = evA.stmIsWhite ? "-#" : "+#";
                    } else if (evA.isMate) {
                        const int wm = analysis::whiteMate(evA);
                        p.evalStr = wm > 0 ? "M+" + std::to_string(wm)
                                           : "M-" + std::to_string(-wm);
                    } else {
                        char buf[16];
                        std::snprintf(buf, sizeof buf, "%+.1f", evA.cp / 100.0);
                        p.evalStr = buf;
                    }
                    plies.push_back(p);
                    spark += analysis::winGlyph(analysis::whiteWinPercent(evA));
                    // Tick after every ply: a long review can run for minutes
                    // and the counter must keep moving.
                    std::lock_guard<std::mutex> plk(ai->mtx);
                    ai->progress = "Analyzing move " + std::to_string(i / 2 + 1) +
                                   "/" + std::to_string(moveSans.size()) + "...";
                    if (ai->loopOpen) screenPtr->PostEvent(Event::Custom);
                }
            }
            analysis::Summary summary = analysis::summarize(plies);
            // Engine coach line: a deterministic one-liner from the analysis
            // data itself (worst blunder/erred move + accuracy comparison).
            std::string coach = analysis::coachLine(summary, plies);
            if (coach.size() > 68) coach = coach.substr(0, 68) + "...";
            std::lock_guard<std::mutex> lk(ai->mtx);
            ai->done = true;
            ai->phase = 3;
            ai->plies = std::move(plies);
            ai->fens = std::move(fens);
            ai->summary = summary;
            ai->spark = std::move(spark);
            ai->coach = std::move(coach);
            ai->err = std::move(err);
            if (ai->loopOpen) screenPtr->PostEvent(Event::Custom);
        }).detach();
    };

    // Live Coach: one Stockfish review of the position before and after a
    // played move (own engine instance, never blocks the game or bot). The
    // result lands via Event::Custom and shows a verdict line in the footer.
    launchCoach = [&]() {
        if (!coachJob->pending) return;
        CoachJob job = *coachJob;
        coachJob->pending = false;
        int seq;
        {
            std::lock_guard<std::mutex> lk(coach->mtx);
            seq = ++coach->seq;
        }
        coach->busy = true;
        startHeartbeat();
        coachMsg = "Coach is reviewing the move...";
        std::thread([coach, screenPtr = &screen, stockfishExe, job, seq, coachIdx] {
            std::string verdict, line;
            Stockfish ceng;
            if (stockfishExe.empty() || !ceng.start(stockfishExe)) {
                line = "Coach unavailable - Stockfish not found.";
            } else {
                ceng.setOption("UCI_LimitStrength", "false");
                ceng.setOption("Skill Level", "20");
                ceng.setOption("Threads", "1");
                ceng.setOption("Hash", "16");
                AnalyseResult before, after;
                if (!ceng.analyse(job.preFen, kAnalysisDepth, 700, before) ||
                    !ceng.analyse(job.postFen, kAnalysisDepth, 700, after)) {
                    line = "Coach analysis failed.";
                } else {
                    analysis::Eval evB, evA;
                    evB.cp = before.cp;
                    evB.mate = before.mate;
                    evB.isMate = before.isMate;
                    evB.stmIsWhite = job.moverWhite;
                    evA.cp = after.cp;
                    evA.mate = after.mate;
                    evA.isMate = after.isMate;
                    evA.stmIsWhite = !job.moverWhite;
                    const double epLoss =
                        analysis::expectedPoints(evB, job.moverWhite) -
                        analysis::expectedPoints(evA, job.moverWhite);
                    const bool playedBest =
                        !before.bestmove.empty() && before.bestmove == job.playedUci;
                    const auto v = analysis::classifyMove(playedBest, epLoss, evB, evA);
                    verdict = analysis::verdictName(v);
                    std::string bestSan;
                    if (!playedBest) {
                        ChessBoard lb;
                        Move bm{{-1, -1}, {-1, -1}};
                        if (lb.setFen(job.preFen) &&
                            matchUciMove(before.bestmove, lb.legalMoves(), bm))
                            bestSan = lb.moveToSan(bm);
                    }
                    // Persona voice: verdict order matches coachVerdictLine's
                    // index contract (Best .. Blunder).
                    const CoachPersona& persona = coachAt(coachIdx);
                    const int vIdx = static_cast<int>(v);
                    line = std::string(analysis::verdictGlyph(v)) + " " + verdict +
                           " " + job.playedSan + " - " +
                           coachVerdictLine(persona, vIdx);
                    if (!bestSan.empty() && bestSan != job.playedSan)
                        line += " (best " + bestSan + ")";
                }
            }
            {
                std::lock_guard<std::mutex> lk(coach->mtx);
                if (coach->loopOpen && coach->seq == seq) {
                    coach->done = true;
                    coach->postFen = job.postFen;
                    coach->verdict = verdict;
                    coach->line = line;
                }
                coach->busy = false;
                if (coach->loopOpen) screenPtr->PostEvent(Event::Custom);
            }
        }).detach();
    };
    auto queueCoach = [&](const std::string& preFen, const std::string& postFen,
                          const std::string& uci, const std::string& san,
                          bool moverWhite) {
        coachJob->preFen = preFen;
        coachJob->postFen = postFen;
        coachJob->playedUci = uci;
        coachJob->playedSan = san;
        coachJob->moverWhite = moverWhite;
        coachJob->pending = true;
        if (!coach->busy.load()) launchCoach();
    };

    // Analysis gating, shared by the 'A' key (any time) and the 'a' alias
    // (game over only, where no move can be typed).
    auto tryAnalyse = [&]() {
        if (ai->busy) return true;
        if (sans.empty()) {
            statusMsg = "No moves to analyse yet.";
            moveError = true;
            return true;
        }
        if (!gameOver && mode != Mode::PassAndPlay) {
            statusMsg = "Analysis reviews a finished game - finish it first (resigning erases the game).";
            moveError = true;
            return true;
        }
        launchAnalysis();
        return true;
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
        copyHint.clear();
    };

    // Clock helpers. The clock runs in Play on Person and vs Bot games when
    // a timed preset is selected; ticked from Custom events and synced on
    // every move so the displayed time stays accurate between redraws.
    auto resetClock = [&]() {
        const TimeControl& tc = timeControlAt(timeIdx);
        clockMs[0] = clockMs[1] = tc.baseSec * 1000;
        clockIncMs = tc.incSec * 1000;
        clockOn = tc.baseSec > 0 && (mode == Mode::PassAndPlay || mode == Mode::VsAI);
        clockAt = std::chrono::steady_clock::now();
    };
    auto syncClock = [&]() {
        if (!clockOn) return;
        const auto now = std::chrono::steady_clock::now();
        if (gameOver || showMenu || overlay != Overlay::None) {
            clockAt = now;  // paused while a menu/overlay is open
            return;
        }
        const int elapsed = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(now - clockAt).count());
        clockAt = now;
        if (elapsed <= 0) return;
        const int side = board.sideToMove() == Side::White ? 0 : 1;
        clockMs[side] -= elapsed;
        if (clockMs[side] <= 0) {
            clockMs[side] = 0;
            clockOn = false;
            gameOver = true;
            const Side loser = board.sideToMove();
            const Side winner = loser == Side::White ? Side::Black : Side::White;
            resultStr = sideName(winner) + " Wins on time!";
            resultTag = winner == Side::White ? "1-0" : "0-1";
            statusMsg = resultStr + " [m]enu [r]ematch [q]uit";
            moveError = false;
            copyHint.clear();
        }
    };

    // Wipe everything back to a fresh board in the current mode.
    auto captureBaseline = [&]() {
        for (int s = 0; s < 2; ++s)
            for (int t = 0; t < 7; ++t) baseCounts[s][t] = 0;
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 8; ++c) {
                Piece p = board.at(Square{r, c});
                if (p.type != PieceType::Empty)
                    ++baseCounts[static_cast<int>(p.color)][static_cast<int>(p.type)];
            }
    };

    auto resetGameState = [&]() {
        board.reset();
        captureBaseline();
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
        copyHint.clear();
        botChat.clear();
        coachMsg.clear();
        coachJob->pending = false;
        {
            std::lock_guard<std::mutex> lk(coach->mtx);
            coach->seq++;
        }
        recordPosition();
        history.push_back(snapshotNow());
        resetClock();
    };

    // Queue the AI reply when it is the engine's turn (VsAI: the side that is
    // not humanSide).
    auto maybeAI = [&]() {
        if (gameOver) return;
        if (mode == Mode::VsAI) {
            if (board.sideToMove() == humanSide) return;
            // Defer the blocking engine call one loop iteration: the
            // "thinking" status renders first, so the board never freezes
            // without feedback.
            ai->busy = true;
            pendingAi = true;
            {
                const Bot& bot = botAt(botIdx);
                statusMsg = std::string(bot.name) +
                            (bot.random ? " is moving..." : " is thinking...");
            }
            moveError = false;
            startHeartbeat();
            screen.PostEvent(Event::Custom);
            return;
        }
    };

    // Apply one bot's UCI strength options to the running engine (Limit
    // Strength + Elo when the bot targets one, else Skill Level, threads,
    // hash; MultiPV stays 1). Every option flushes isready, so the next
    // search sees it; false on a dead engine.
    auto applyBotOptions = [&](const Bot& b) -> bool {
        if (!engine.running()) return false;
        if (!engine.setOption("UCI_LimitStrength", b.eloLimit ? "true" : "false"))
            return false;
        if (b.eloLimit && !engine.setOption("UCI_Elo", std::to_string(b.elo)))
            return false;
        if (!engine.setOption("Skill Level", std::to_string(b.skill))) return false;
        if (!engine.setOption("Threads", std::to_string(b.threads))) return false;
        if (!engine.setOption("Hash", std::to_string(b.hashMb))) return false;
        if (!engine.setOption("MultiPV", "1")) return false;
        return true;
    };

    // Chess.com-style bot chat: after any move in vs-bot games the bot may
    // react (player move) or comment (its own move), and speak the end lines
    // when the game just finished. chatPct is the per-move chance; weak bots
    // chat constantly, Nox barely talks.
    auto botSpeak = [&](const char* line) {
        if (!line || !*line) return;
        botChat = std::string(botAt(botIdx).name) + ": \"" + line + "\"";
    };
    auto botChatHook = [&]() {
        if (mode != Mode::VsAI) return;
        const Bot& b = botAt(botIdx);
        static std::mt19937 crng((std::random_device())());
        if (gameOver) {
            const char* line = nullptr;
            if (resultStr.find("checkmate") != std::string::npos)
                line = board.isCheckmate(humanSide) ? b.winLine : b.loseLine;
            else if (!resultStr.empty())
                line = b.drawLine;
            if (line) botSpeak(line);
            return;
        }
        if (b.chatPct <= 0) return;
        if (std::uniform_int_distribution<int>(1, 100)(crng) > b.chatPct) return;
        const bool botJustMoved = board.sideToMove() == humanSide;
        const char* const* pool = botJustMoved ? b.ownChats : b.reactions;
        const int n = botJustMoved ? b.ownN : b.reactionN;
        if (!pool || n <= 0) return;
        botSpeak(pool[std::uniform_int_distribution<int>(0, n - 1)(crng)]);
    };

    auto startNewGame = [&]() {
        resetGameState();
        showMenu = false;
        if (mode == Mode::VsAI) {
            // Your side sits at the bottom; as Black the engine moves first.
            boardFlipped = humanSide == Side::Black;
            cursor = humanSide == Side::Black ? Square{1, 4} : Square{6, 4};
        }
        statusMsg = (mode == Mode::VsAI && blind)
                        ? "Blindfold: you are " + sideName(humanSide) + ". Type moves like e2e4."
                        : (mode == Mode::VsAI)
                              ? sideName(board.sideToMove()) + " to move. You are " +
                                    sideName(humanSide) + "."
                              : "White to move.";
        // vs a Stockfish bot: the engine must be up before the game starts; a
        // missing or broken engine bounces back to the menu with a hint.
        // Rematches reuse the running process (ucinewgame resets its state).
        if (mode == Mode::VsAI) {
            const Bot& bot = botAt(botIdx);
            if (!bot.random) {
                if (stockfishExe.empty() ||
                    (!engine.running() && !engine.start(stockfishExe))) {
                    showMenu = true;
                    statusMsg = stockfishExe.empty()
                        ? "Stockfish not found - run 'make engine' (or pkg install stockfish)."
                        : "Stockfish failed to start - check the engine binary.";
                    return;
                }
                // Apply the bot's strength options before ucinewgame so they
                // stick for every search of this game.
                if (!applyBotOptions(bot)) {
                    showMenu = true;
                    statusMsg = "Stockfish failed to configure - check the engine binary.";
                    return;
                }
                engine.newGame();
            }
            if (board.sideToMove() != humanSide) maybeAI();
            botChat.clear();
            const Bot& ib = botAt(botIdx);
            if (ib.chatPct > 0 && ib.intro) {
                static std::mt19937 irng((std::random_device())());
                if (std::uniform_int_distribution<int>(1, 100)(irng) <= ib.chatPct)
                    botSpeak(ib.intro);
            }
        }
        if (mode == Mode::Battle) {
            auto bl = [&](const BOpp& o) -> std::string {
                if (o.kind == 1) return "Stockfish";
                return botAt(o.botIdx).name;
            };
            statusMsg = "Battle: " + bl(battleWhite) + " (White) vs " + bl(battleBlack) +
                        " (Black) - watching.";
            auto needsEngine = [&](const BOpp& o) -> bool {
                if (o.kind == 1) return true;
                if (o.kind == 0) return !botAt(o.botIdx).random;
                return false;
            };
            if (needsEngine(battleWhite) || needsEngine(battleBlack)) {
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
            battleStart();
        }
    };

    auto startPuzzle = [&](int idx) {
        puzzleIdx = ((idx % kPuzzleCount) + kPuzzleCount) % kPuzzleCount;
        const Puzzle& p = puzzleAt(puzzleIdx);
        resetGameState();
        mode = Mode::Puzzle;
        blind = false;
        humanSide = Side::White;
        showMenu = false;
        puzzleStep = 0;
        puzzlePlayback = false;
        pendingPuzzle = false;
        ai->busy = false;
        board.setFen(p.fen);
        captureBaseline();
        boardFlipped = false;
        cursor = {6, 4};
        recordPosition();
        history.clear();
        history.push_back(snapshotNow());
        histPos = 0;
        gameOver = false;
        resultStr.clear();
        resultTag = "*";
        statusMsg = "Puzzle #" + std::to_string(puzzleIdx + 1) + " (" + p.tier +
                    ") - " + puzzleGoal(p) +
                    ": White to move. [r]etry [p]ick [m]enu";
        moveError = false;
    };

    auto startLearn = [&](int idx) {
        learnIdx = ((idx % kChallengeCount) + kChallengeCount) % kChallengeCount;
        const Challenge& c = challengeAt(learnIdx);
        resetGameState();
        mode = Mode::Learn;
        blind = false;
        showMenu = false;
        learnStep = 0;
        learnHintsShown = 0;
        learnPlayback = false;
        pendingLearn = false;
        ai->busy = false;
        board.setFen(c.fen);
        captureBaseline();
        humanSide = board.sideToMove();
        boardFlipped = humanSide == Side::Black;
        cursor = humanSide == Side::Black ? Square{1, 4} : Square{6, 4};
        recordPosition();
        history.clear();
        history.push_back(snapshotNow());
        histPos = 0;
        gameOver = false;
        resultStr.clear();
        resultTag = "*";
        statusMsg = "Learn #" + std::to_string(learnIdx + 1) + " (" + c.track +
                    "): " + c.title + " - " + c.goal + " " +
                    sideName(board.sideToMove()) + " to move. [H]int [r]etry [p]ick [m]enu";
        moveError = false;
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
        copyHint.clear();  // a new position invalidates an old game-over copy note
        Side side = board.sideToMove();
        if (board.isCheckmate(side)) {
            gameOver = true;
            {
                const Side winner = side == Side::White ? Side::Black : Side::White;
                if (mode == Mode::Battle) {
                    const BOpp& o = winner == Side::White ? battleWhite : battleBlack;
                    const std::string wname =
                        (o.kind == 1) ? std::string("Stockfish") : botAt(o.botIdx).name;
                    resultStr = wname + " (" + sideName(winner) + ") Wins by checkmate!";
                } else {
                    resultStr = sideName(winner) + std::string(" Wins by checkmate!");
                }
            }
            resultTag = (side == Side::White) ? "0-1" : "1-0";
        } else if (board.isStalemate(side)) {
            gameOver = true;
            resultStr = "Draw by stalemate.";
            resultTag = "1/2-1/2";
        } else if (checkDraw()) {
            gameOver = true;
        } else {
            statusMsg = turnStatus();
            // Blindfold: announce the move that was just played.
            if (blind && !sans.empty()) statusMsg = sans.back() + " played - " + statusMsg;
        }
    };

    // Apply a move (already known legal) and update history + status.
    auto commitMove = [&](const Move& m) {
        const std::string preFen = board.fullFen();
        const bool moverWhite = board.sideToMove() == Side::White;
        if (mode == Mode::Puzzle && !puzzlePlayback) {
            const Puzzle& p = puzzleAt(puzzleIdx);
            if (puzzleStep < 0 || puzzleStep >= p.moves) return;
            Move want{{-1, -1}, {-1, -1}};
            if (!matchUciMove(p.solution[puzzleStep], board.legalMoves(), want) ||
                m.from != want.from || m.to != want.to || m.promotion != want.promotion) {
                statusMsg = "Not the move - try again. ([r]etry, [p]ick, [m]enu)";
                moveError = true;
                inputBuf.clear();
                selected = {-1, -1};
                legalTargets.clear();
                awaitingPromotion = false;
                return;
            }
        }
        if (mode == Mode::Learn && !learnPlayback) {
            const Challenge& c = challengeAt(learnIdx);
            if (learnStep < 0 || learnStep >= challengeSolutionLen(c)) return;
            Move want{{-1, -1}, {-1, -1}};
            if (!matchUciMove(c.solution[learnStep], board.legalMoves(), want) ||
                m.from != want.from || m.to != want.to || m.promotion != want.promotion) {
                statusMsg = "Not the move - try again. ([H]int, [r]etry, [p]ick, [m]enu)";
                moveError = true;
                inputBuf.clear();
                selected = {-1, -1};
                legalTargets.clear();
                awaitingPromotion = false;
                return;
            }
        }
        std::string san = board.moveToSan(m);
        const std::string playedUci = analysis::uciString(m);
        syncClock();  // charge the mover's elapsed time before switching sides
        board.makeMove(m);
        if (clockOn && (mode == Mode::PassAndPlay || mode == Mode::VsAI))
            clockMs[moverWhite ? 0 : 1] += clockIncMs;
        recordPosition();
        sans.push_back(san);
        selected = {-1, -1};
        legalTargets.clear();
        inputBuf.clear();
        moveError = false;
        postMoveStatus();
        botChatHook();
        if (mode == Mode::PassAndPlay && pppRotate)
            boardFlipped = (board.sideToMove() == Side::Black);
        // A fresh move abandons any redo tail.
        if (histPos + 1 < history.size()) history.resize(histPos + 1);
        history.push_back(snapshotNow());
        histPos = history.size() - 1;
        // Coach: review human moves live in regular games (not blindfold,
        // puzzle, learn or battle). Vs the bot only the human's own moves.
        const bool coachThisMove =
            coachOn && !gameOver &&
            (mode == Mode::PassAndPlay ||
             (mode == Mode::VsAI && !blind &&
              moverWhite == (humanSide == Side::White)));
        if (coachThisMove)
            queueCoach(preFen, board.fullFen(), playedUci, san, moverWhite);
        if (mode == Mode::Puzzle) {
            const Puzzle& p = puzzleAt(puzzleIdx);
            if (puzzlePlayback) {
                puzzlePlayback = false;
                ++puzzleStep;
                if (puzzleStep >= p.moves) {
                    gameOver = true;
                    resultStr = "Puzzle #" + std::to_string(puzzleIdx + 1) +
                                " solved! (" + p.tier + ")";
                    statusMsg = resultStr + " - [n]ext [r]etry [p]ick [m]enu";
                    resultTag = "*";
                    puzzleSolved |= (1ULL << puzzleIdx);
                    saveSolvedMask(puzzleSolved);
                    return;
                }
                statusMsg = "Correct! Your move - " + puzzleGoal(p) + ".";
                moveError = false;
            } else {
                ++puzzleStep;
                if (puzzleStep >= p.moves) {
                    gameOver = true;
                    resultStr = "Puzzle #" + std::to_string(puzzleIdx + 1) +
                                " solved! (" + p.tier + ")";
                    statusMsg = resultStr + " - [n]ext [r]etry [p]ick [m]enu";
                    resultTag = "*";
                    puzzleSolved |= (1ULL << puzzleIdx);
                    saveSolvedMask(puzzleSolved);
                    return;
                }
                pendingPuzzle = true;
                ai->busy = true;
                statusMsg = "Correct! Opponent replies...";
                moveError = false;
                screen.PostEvent(Event::Custom);
            }
        }
        if (mode == Mode::Learn) {
            const Challenge& c = challengeAt(learnIdx);
            const int total = challengeSolutionLen(c);
            if (learnPlayback) {
                learnPlayback = false;
                ++learnStep;
                if (learnStep >= total) {
                    gameOver = true;
                    resultStr = "Learn #" + std::to_string(learnIdx + 1) +
                                " solved: " + c.title;
                    statusMsg = c.explain;
                    resultTag = "*";
                    learnSolved |= (1ULL << learnIdx);
                    saveLearnMask(learnSolved);
                    return;
                }
                statusMsg = "Correct! Your move - " + std::string(c.goal);
                moveError = false;
            } else {
                ++learnStep;
                if (learnStep >= total) {
                    gameOver = true;
                    resultStr = "Learn #" + std::to_string(learnIdx + 1) +
                                " solved: " + c.title;
                    statusMsg = c.explain;
                    resultTag = "*";
                    learnSolved |= (1ULL << learnIdx);
                    saveLearnMask(learnSolved);
                    return;
                }
                pendingLearn = true;
                ai->busy = true;
                statusMsg = "Correct! Opponent replies...";
                moveError = false;
                screen.PostEvent(Event::Custom);
            }
        }
    };

    auto runPuzzleReply = [&]() {
        if (mode != Mode::Puzzle || gameOver) return;
        const Puzzle& p = puzzleAt(puzzleIdx);
        if (puzzleStep < 0 || puzzleStep >= p.moves) return;
        Move m{{-1, -1}, {-1, -1}};
        if (!matchUciMove(p.solution[puzzleStep], board.legalMoves(), m)) {
            statusMsg = "Puzzle solution unavailable.";
            moveError = true;
            return;
        }
        puzzlePlayback = true;
        commitMove(m);
    };

    auto runLearnReply = [&]() {
        if (mode != Mode::Learn || gameOver) return;
        const Challenge& c = challengeAt(learnIdx);
        if (learnStep < 0 || learnStep >= challengeSolutionLen(c)) return;
        Move m{{-1, -1}, {-1, -1}};
        if (!matchUciMove(c.solution[learnStep], board.legalMoves(), m)) {
            statusMsg = "Learn reply unavailable.";
            moveError = true;
            return;
        }
        learnPlayback = true;
        commitMove(m);
    };

    // Scripted opening books for the streamer clones (both colours). Each
    // line is a full SAN move sequence from the start (both sides); '*' lets
    // the opponent play anything. A bot only follows its line while the real
    // game history matches the prefix, so a gambit actually happens instead
    // of a random pseudo-opening, and deviating falls back to its Stockfish
    // rating. This mirrors bookMove() in app.js.
    auto botBookMove = [&](const Bot& bot, Move& out) -> bool {
        const bool white = board.sideToMove() == Side::White;
        static const char* const kAnnyW[] = {"d4", "*", "c4"};
        static const char* const kRittyW[] = {"e4", "c6", "d4", "d5", "Nc3", "dxe4", "Nxe4", "Nf6", "Ng5", "h6", "Nxf7"};
        static const char* const kMevyW[] = {"d4", "*", "c4", "*", "Nc3"};
        static const char* const kMevyB[] = {"d4", "d5", "*", "e6", "*", "Nf6"};
        static const char* const kRosyW[] = {"d4", "*", "Bf4", "*", "e3", "*", "Nf3"};
        static const char* const kRosyB[] = {"e4", "e5", "Nf3", "Nf6", "Nxe5", "Nc6", "Nxc6", "dxc6", "*", "Bc5", "*", "Bg4", "*", "Qd4"};
        static const char* const kHikuW[] = {"e4", "*", "Ke2"};
        static const char* const kHikuB[] = {"e4", "e5", "*", "Ke7"};
        const char* const* line = nullptr;
        int n = 0;
        if (white) {
            if (bot.name == std::string("Anny")) { line = kAnnyW; n = 3; }
            else if (bot.name == std::string("Ritty")) { line = kRittyW; n = 11; }
            else if (bot.name == std::string("Mevy")) { line = kMevyW; n = 5; }
            else if (bot.name == std::string("Rosy")) { line = kRosyW; n = 7; }
            else if (bot.name == std::string("Hiku")) { line = kHikuW; n = 3; }
        } else {
            if (bot.name == std::string("Mevy")) { line = kMevyB; n = 6; }
            else if (bot.name == std::string("Rosy")) { line = kRosyB; n = 14; }
            else if (bot.name == std::string("Hiku")) { line = kHikuB; n = 4; }
        }
        if (!line || static_cast<int>(sans.size()) >= n) return false;
        for (size_t i = 0; i < sans.size(); ++i) {
            if (std::string(line[i]) == "*") continue;
            if (normSan(line[i]) != normSan(sans[i])) return false;
        }
        const std::string expected = line[sans.size()];
        if (expected == "*") return false;
        for (const Move& m : board.legalMoves()) {
            if (normSan(board.moveToSan(m)) == normSan(expected)) {
                out = m;
                return out.from.row >= 0;
            }
        }
        return false;
    };

    // The bot's reply, run from the Custom handler one loop iteration after
    // maybeAI deferred it (see maybeAI). Fib always picks the worst-scoring
    // legal move without any engine; weaker ladder bots sometimes pick from
    // the bottom third; the rest search with their UCI options, depth cap and
    // move time.
    auto runVsAiMove = [&]() {
        std::vector<Move> legal = board.legalMoves();
        if (legal.empty()) return;
        const Bot& bot = botAt(botIdx);
        Move bm{{-1, -1}, {-1, -1}};
        if (botBookMove(bot, bm)) {
            commitMove(bm);
            return;
        }
        static std::mt19937 rng((std::random_device())());
        if (bot.random) {
            commitMove(pickBlunderMove(board, legal, rng, true));
            return;
        }
        if (bot.blunderPct > 0 &&
            std::uniform_int_distribution<int>(1, 100)(rng) <= bot.blunderPct) {
            commitMove(pickBlunderMove(board, legal, rng, false));
            return;
        }
        std::string uci;
        Move m{{-1, -1}, {-1, -1}};
        // Engine output is untrusted: matchUciMove re-validates the bestmove
        // against the legal moves before anything commits.
        if (engine.think(board.fullFen(), bot.moveTimeMs, uci, bot.depth) &&
            matchUciMove(uci, board.legalMoves(), m) && m.from.row >= 0) {
            commitMove(m);
            return;
        }
        // Engine missing, dead, or wedged: the game pauses here rather than
        // inventing a move. r / u / s / q still respond.
        statusMsg = "Stockfish unavailable - [r] restart, [u] undo, [q] quit.";
        moveError = true;
    };

    // Battle: who is on the move and its opponent entry.
    auto battleOpp = [&]() -> const BOpp& {
        return board.sideToMove() == Side::White ? battleWhite : battleBlack;
    };
    auto battleLabel = [&](const BOpp& o) -> std::string {
        if (o.kind == 1) return "Stockfish";
        return botAt(o.botIdx).name;
    };
    // Raw Stockfish side: full strength, fixed think budget.
    auto applyStockfishOpts = [&]() -> bool {
        if (!engine.running()) return false;
        if (!engine.setOption("UCI_LimitStrength", "false")) return false;
        if (!engine.setOption("Skill Level", "20")) return false;
        if (!engine.setOption("Threads", "2")) return false;
        if (!engine.setOption("Hash", "32")) return false;
        if (!engine.setOption("MultiPV", "1")) return false;
        return true;
    };
    // Queue the next battle move (engine sides defer the blocking search one
    // loop iteration like maybeAI).
    auto maybeBattle = [&]() {
        if (gameOver) return;
        if (mode != Mode::Battle || overlay != Overlay::None) return;
        if (battleAbort) {
            battleAbort = false;
            return;
        }
        const BOpp& o = battleOpp();
        ai->busy = true;
        pendingBattle = true;
        const bool fast = (o.kind == 0) ? botAt(o.botIdx).random : false;
        statusMsg = battleLabel(o) + (fast ? " is moving..." : " is thinking...");
        moveError = false;
        startHeartbeat();
        screen.PostEvent(Event::Custom);
    };
    // The engine side's move, from the Custom handler (status rendered first).
    auto runBattleMove = [&]() {
        if (battleAbort) {
            battleAbort = false;
            return;
        }
        std::vector<Move> legal = board.legalMoves();
        if (legal.empty()) return;
        const BOpp& o = battleOpp();
        static std::mt19937 brng((std::random_device())());
        if (o.kind == 0) {
            const Bot& bot = botAt(o.botIdx);
            Move bm{{-1, -1}, {-1, -1}};
            if (botBookMove(bot, bm)) {
                commitMove(bm);
                maybeBattle();
                return;
            }
            if (bot.random) {
                commitMove(pickBlunderMove(board, legal, brng, true));
                maybeBattle();
                return;
            }
            if (bot.blunderPct > 0 &&
                std::uniform_int_distribution<int>(1, 100)(brng) <= bot.blunderPct) {
                commitMove(pickBlunderMove(board, legal, brng, false));
                maybeBattle();
                return;
            }
            if (!applyBotOptions(bot) || !engine.running()) {
                statusMsg = "Stockfish unavailable - [r] restart, [q] quit.";
                moveError = true;
                return;
            }
            std::string uci;
            Move m{{-1, -1}, {-1, -1}};
            if (engine.think(board.fullFen(), bot.moveTimeMs, uci, bot.depth) &&
                matchUciMove(uci, board.legalMoves(), m) && m.from.row >= 0) {
                commitMove(m);
                maybeBattle();
                return;
            }
            statusMsg = "Stockfish unavailable - [r] restart, [q] quit.";
            moveError = true;
            return;
        }
        // Raw Stockfish side.
        if (!applyStockfishOpts()) {
            statusMsg = "Stockfish unavailable - [r] restart, [q] quit.";
            moveError = true;
            return;
        }
        std::string uci;
        Move m{{-1, -1}, {-1, -1}};
        if (engine.think(board.fullFen(), 800, uci, 0) &&
            matchUciMove(uci, board.legalMoves(), m) && m.from.row >= 0) {
            commitMove(m);
            maybeBattle();
            return;
        }
        statusMsg = "Stockfish unavailable - [r] restart, [q] quit.";
        moveError = true;
    };
    battleStart = maybeBattle;

    // Hint (key H): ask the game engine for its preferred move in the current
    // position and show it in the status line. Runs from the Custom handler so
    // the "looking for a hint" status renders first; always searches at full
    // strength (LimitStrength off, Skill 20), then restores the bot's
    // strength for later moves.
    auto runHint = [&]() {
        if (stockfishExe.empty() || (!engine.running() && !engine.start(stockfishExe))) {
            statusMsg = stockfishExe.empty()
                ? "Hints need Stockfish - run 'make engine' (or pkg install stockfish)."
                : "Stockfish failed to start - no hint.";
            moveError = true;
            return;
        }
        const Bot& bot = botAt(botIdx);
        engine.setOption("UCI_LimitStrength", "false");
        engine.setOption("Skill Level", "20");
        std::string uci;
        Move m{{-1, -1}, {-1, -1}};
        if (engine.think(board.fullFen(), kHintMoveTimeMs, uci) &&
            matchUciMove(uci, board.legalMoves(), m) && m.from.row >= 0) {
            statusMsg = "Hint: " + board.moveToSan(m) + " (" + uci + ")";
            moveError = false;
        } else {
            statusMsg = "No hint available.";
            moveError = true;
        }
        applyBotOptions(bot);
    };

    // Human may only move on their own turn: Play on Person always; vs
    // the bot / Blindfold only on humanSide; battle never.
    // Without this gate cursor moves or typed moves played FOR the engine
    // while it was thinking.
    auto humanToMove = [&]() -> bool {
        if (mode == Mode::VsAI) return board.sideToMove() == humanSide;
        if (mode == Mode::Battle) return false;
        if (mode == Mode::Puzzle)
            return board.sideToMove() == Side::White && !ai->busy;
        if (mode == Mode::Learn)
            return !ai->busy.load() && !gameOver && (learnStep % 2 == 0);
        return true;
    };
    auto aiWaitMsg = [&]() -> std::string {
        if (mode == Mode::Puzzle || mode == Mode::Learn)
            return std::string("Wait - opponent replies.");
        std::string who = (mode == Mode::VsAI)
                              ? botAt(botIdx).name
                              : battleLabel(battleOpp());
        return std::string("Wait - ") + who + " is moving.";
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
            history[target].board.sideToMove() != humanSide)
            --target;
        histPos = target;
        restore(history[histPos]);
        if (mode == Mode::PassAndPlay && pppRotate)
            boardFlipped = (board.sideToMove() == Side::Black);
        // Vs AI: a restored position with the engine to move (e.g. a FEN
        // loaded with the engine first) still needs a reply, or the game
        // would sit waiting on nobody. commitMove truncates the redo tail so
        // history stays consistent. Set the status afterwards so the AI's
        // turn info does not clobber it.
        if (mode == Mode::VsAI && !gameOver && board.sideToMove() != humanSide)
            maybeAI();
        // Battle: undoing a finished game resumes the fight from the restored
        // position (no human side to move, so nothing else would restart it).
        if (mode == Mode::Battle && !gameOver)
            maybeBattle();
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
        if (mode == Mode::PassAndPlay && pppRotate)
            boardFlipped = (board.sideToMove() == Side::Black);
        // Vs AI: if the restored position has the engine to move (human move
        // recorded, reply not yet), let the engine reply again.
        if (mode == Mode::VsAI && !gameOver && board.sideToMove() != humanSide)
            maybeAI();
        if (mode == Mode::Battle && !gameOver)
            maybeBattle();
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

    // Enter on the cursor square: select, move, or deselect.
    auto cursorAction = [&]() {
        if (!humanToMove()) {
            statusMsg = aiWaitMsg();
            moveError = false;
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
            if (isOwnPiece(cursor)) {
                selectPiece(cursor);
                return true;
            }
            statusMsg = "Not a legal move.";
            moveError = true;
            return true;
        }
        if (isOwnPiece(cursor)) {
            selectPiece(cursor);
            return true;
        }
        statusMsg = "Cursor on one of your pieces (" + sideName(board.sideToMove()) +
                    " to move).";
        moveError = false;
        return true;
    };

    // Board rows: file/rank labels plus the 8 ranks. withUi adds the in-game
    // layers (cursor block, selection, legal targets, last move, checked
    // king); the analysis preview passes false for a plain position.
    auto boardRows = [&](const ChessBoard& b, bool withUi) -> Elements {
        Elements rows;
        Elements topLabels;
        topLabels.push_back(text(" ") | size(WIDTH, EQUAL, 2));
        for (int c = 0; c < 8; ++c)
            topLabels.push_back(text(std::string(1, char('a' + (boardFlipped ? 7 - c : c)))) |
                                center | size(WIDTH, EQUAL, CELL_W));
        rows.push_back(hbox(std::move(topLabels)));

        // King-in-check highlight target.
        Side stm = b.sideToMove();
        Square checkedKing{-1, -1};
        if (withUi && b.isCheck(stm)) checkedKing = b.findKing(stm);

        // Resolve one square's highlight layers into fg/bg variables. Applied
        // once via color()/bgcolor(): FTXUI does not let a second (outer)
        // style decorator override the base cell's color, so chained
        // overrides silently lose. Layer order: last move, legal targets,
        // selection, checked king, cursor block (wins).
        auto squareStyle = [&](int r, int c, const Piece& p, Color& bg, Color& fg,
                               bool& isBold, bool& isTarget) {
            isTarget = false;
            if (withUi)
                for (auto& t : legalTargets)
                    if (t.row == r && t.col == c) isTarget = true;
            const BoardTheme& th = themeAt(themeIdx);
            bg = squareColor(r, c) == Side::White ? th.light : th.dark;
            fg = (p.color == Side::White) ? Color::White : Color::Black;
            isBold = false;
            if (!withUi) return;
            if (b.hasLastMove() &&
                ((b.lastMove().from.row == r && b.lastMove().from.col == c) ||
                 (b.lastMove().to.row == r && b.lastMove().to.col == c)))
                bg = th.lastMove;
            if (isTarget)
                bg = (p.type != PieceType::Empty) ? th.capture : Color::CyanLight;
            if (selected.row == r && selected.col == c) bg = Color::YellowLight;
            if (checkedKing.row == r && checkedKing.col == c) {
                fg = Color::RedLight;
                isBold = true;
            }
            if (cursor.row == r && cursor.col == c && mode != Mode::Battle) {
                bg = Color::White;
                fg = Color::Black;
                isBold = true;
            }
        };

        for (int r = 0; r < 8; ++r) {
            // Display row/column map onto board coordinates when flipped.
            const int br = boardFlipped ? 7 - r : r;
            Elements cols;
            cols.push_back(text(std::string(1, char('1' + (boardFlipped ? r : 7 - r)))) |
                           center | size(WIDTH, EQUAL, 2));
            for (int c = 0; c < 8; ++c) {
                const int bc = boardFlipped ? 7 - c : c;
                Square sq{br, bc};
                Piece p = b.at(sq);
                // Pad the glyph with spaces to the cell width so the
                // background color fills every column (size() padding uses
                // the default bg, which showed up as vertical gaps).
                // Derived from CELL_W so widening never drifts out of sync.
                const std::string pad((CELL_W - 1) / 2, ' ');
                std::string content = pad + glyph(p) + pad;

                Color bg, fg;
                bool isBold = false, isTarget = false;
                squareStyle(br, bc, p, bg, fg, isBold, isTarget);
                if (isTarget && p.type == PieceType::Empty) content = pad + "•" + pad;

                // Bold glyphs: the research-backed visibility boost — every
                // terminal-chess reference (termchess, chesswav) bolds them.
                Element cell = text(content) | color(fg) | bgcolor(bg) | bold |
                               size(WIDTH, EQUAL, CELL_W);
                cols.push_back(cell);
            }
            rows.push_back(hbox(std::move(cols)));
        }
        // Bottom labels: blank corner + file letters.
        Elements bottomLabels;
        bottomLabels.push_back(text(" ") | size(WIDTH, EQUAL, 2));
        for (int c = 0; c < 8; ++c)
            bottomLabels.push_back(text(std::string(1, char('a' + (boardFlipped ? 7 - c : c)))) |
                                   center | size(WIDTH, EQUAL, CELL_W));
        rows.push_back(hbox(std::move(bottomLabels)));
        return rows;
    };

    // Chess.com-style player bar: active-turn dot, name, material lead,
    // clock, and captured pieces (opponent pieces missing from the game
    // baseline). Rendered inside the board border, width 42 = board grid.
    auto materialValue = [](PieceType t) -> int {
        switch (t) {
            case PieceType::Pawn: return 1;
            case PieceType::Knight: case PieceType::Bishop: return 3;
            case PieceType::Rook: return 5;
            case PieceType::Queen: return 9;
            default: return 0;
        }
    };
    auto playerBar = [&](Side s) -> Element {
        std::string name;
        if (mode == Mode::PassAndPlay)
            name = sideName(s);
        else if (mode == Mode::VsAI)
            name = (s == humanSide) ? std::string("You") : std::string(botAt(botIdx).name);
        else if (mode == Mode::Battle) {
            const BOpp& o = (s == Side::White) ? battleWhite : battleBlack;
            name = (o.kind == 1) ? std::string("Stockfish") : std::string(botAt(o.botIdx).name);
        } else if (mode == Mode::Puzzle)
            name = (s == Side::White) ? std::string("You") : std::string("Opponent");
        else if (mode == Mode::Learn)
            name = (s == Side::White) ? std::string("You") : std::string("Coach");
        else
            name = sideName(s);
        int wm = 0, bm = 0;
        int cur[2][7] = {};
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 8; ++c) {
                Piece p = board.at(Square{r, c});
                if (p.type == PieceType::Empty) continue;
                ++cur[static_cast<int>(p.color)][static_cast<int>(p.type)];
                int v = materialValue(p.type);
                if (p.color == Side::White) wm += v; else bm += v;
            }
        int diff = wm - bm;
        int adv = (s == Side::White) ? diff : -diff;
        bool active = !gameOver && board.sideToMove() == s;
        std::string left = std::string(active ? "● " : "  ") + name;
        if (adv > 0) left += " +" + std::to_string(adv);
        Side opp = s == Side::White ? Side::Black : Side::White;
        std::string caps;
        for (PieceType t : {PieceType::Queen, PieceType::Rook, PieceType::Bishop,
                            PieceType::Knight, PieceType::Pawn}) {
            int missing = baseCounts[static_cast<int>(opp)][static_cast<int>(t)] -
                          cur[static_cast<int>(opp)][static_cast<int>(t)];
            for (int k = 0; k < missing; ++k) caps += glyph(Piece{t, opp});
        }
        bool timed = (mode == Mode::PassAndPlay || mode == Mode::VsAI) &&
                     (clockMs[0] > 0 || clockMs[1] > 0);
        std::string clk = timed ? formatClockMs(clockMs[s == Side::White ? 0 : 1]) : std::string();
        Element bar = hbox({
            text(" " + truncText(left, 20)),
            filler(),
            clk.empty() ? text("") : text(clk + "  "),
            text(truncText(caps, 10) + " ") | dim,
        }) | size(WIDTH, EQUAL, 42);
        if (active) bar = bar | color(Color::GreenLight) | bold;
        else bar = bar | dim;
        return bar;
    };

    auto buildPgnDoc = [&]() {
        // The starting position decides move numbering (Black-to-move games
        // loaded from a FEN keep their fullmove number, e.g. "20... d5").
        Side firstSide = history.empty() ? Side::White : history[0].board.sideToMove();
        int firstNum = history.empty() ? 1 : history[0].board.fullmoveNumber();
        const std::string botName = botAt(botIdx).name;
        const std::string whiteName =
            (mode == Mode::VsAI) ? (humanSide == Side::White ? "Human" : botName)
            : (mode == Mode::Battle) ? battleLabel(battleWhite)
                                 : "White";
        const std::string blackName =
            (mode == Mode::VsAI) ? (humanSide == Side::Black ? "Human" : botName)
            : (mode == Mode::Battle) ? battleLabel(battleBlack)
                                       : "Black";
        return buildPgn(sans, resultTag, firstSide, firstNum, whiteName, blackName,
                        openingName(sans));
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
        } else if (overlay == Overlay::Settings) {
            Elements slines;
            auto pad = [](std::string s, size_t w) {
                if (s.size() < w) s.append(w - s.size(), ' ');
                return s;
            };
            slines.push_back(text("Settings") | bold | color(Color::YellowLight));
            slines.push_back(separator());
            const BoardTheme& curTheme = themeAt(themeIdx);
            slines.push_back(text("  [t]  Board theme  " + pad(curTheme.name, 8) +
                                  "  cycle (saved across restarts)"));
            slines.push_back(text("       swatches:  light · dark · last move · capture") | dim);
            // One preview row per theme: six solid swatches in that theme's
            // own colors, so the palette is visible before it is chosen.
            for (int i = 0; i < kThemeCount; i++) {
                const BoardTheme& t = themeAt(i);
                bool cur = (i == themeIdx);
                slines.push_back(hbox({
                    text(cur ? "> " : "  "),
                    text("  ") | bgcolor(t.light),
                    text("  ") | bgcolor(t.dark),
                    text("  ") | bgcolor(t.light),
                    text("  ") | bgcolor(t.dark),
                    text("  ") | bgcolor(t.lastMove),
                    text("  ") | bgcolor(t.capture),
                    text("  " + std::string(t.name) + (cur ? "   (current)" : "")),
                }));
            }
            slines.push_back(separator());
            slines.push_back(text("  [v]  Flip board   " + pad(boardFlipped ? "on" : "off", 8) +
                                  "  Play on Person"));
            slines.push_back(text("  [c]  Play as      " + pad(sideName(humanSide), 8) +
                                  "  vs the bot / Blindfold"));
            slines.push_back(text("  [C]  Coach        " + pad(coachOn ? "on" : "off", 8) +
                                  "  live Stockfish move feedback"));
            slines.push_back(text("  [k]  Coach persona " +
                                  pad(coachAt(coachIdx).name, 8) + "  " +
                                  coachAt(coachIdx).title));
            slines.push_back(text("  [o]  Time control " +
                                  pad(timeControlAt(timeIdx).label, 8) +
                                  "  clock (Play on Person / vs Bot)"));
            slines.push_back(separator());
            slines.push_back(text("  [Esc] or any other key closes") | dim);
            // Fixed width leaves one cell of padding inside the border on the
            // longest row (the bordered vbox otherwise hugs its longest line).
            body = vbox(std::move(slines)) | size(WIDTH, EQUAL, 62);
        } else if (overlay == Overlay::Pgn) {
            const std::string hint = copyHint.empty()
                ? std::string("c: copy & close, any other key: close")
                : copyHint;
            body = vbox({
                text("PGN - c copies & closes; no border, so selection stays clean") | bold |
                    color(Color::YellowLight),
                separator(),
                textBlock(buildPgnDoc()),
                separator(),
                text(hint) | dim,
            });
        } else if (overlay == Overlay::Fen) {
            const std::string hint = copyHint.empty()
                ? std::string("c: copy & close, any other key: close")
                : copyHint;
            Elements lines;
            lines.push_back(text("FEN - c copies & closes; no border, so selection stays clean") | bold |
                            color(Color::YellowLight));
            lines.push_back(separator());
            // Wrapped so the full six-field FEN fits an 80-column terminal.
            Elements fenLines = textLines(wrapText(board.fullFen()));
            lines.insert(lines.end(), fenLines.begin(), fenLines.end());
            lines.push_back(separator());
            lines.push_back(text(hint) | dim);
            body = vbox(std::move(lines));
        } else if (overlay == Overlay::BotPick) {
            Elements lines;
            lines.push_back(text("Pick your bot") | bold | color(Color::YellowLight));
            lines.push_back(text("Fib random .. Nox maximum - Enter chooses, Esc back") | dim);
            lines.push_back(separator());
            constexpr int kVisible = 14;
            const int count = kBotCount;
            if (botSel < botScroll) botScroll = botSel;
            if (botSel >= botScroll + kVisible) botScroll = botSel - kVisible + 1;
            for (int i = botScroll; i < count && i < botScroll + kVisible; ++i) {
                const Bot& b = botAt(i);
                auto padB = [](std::string s, size_t w) {
                    if (s.size() < w) s.append(w - s.size(), ' ');
                    return s;
                };
                std::string row =
                    (i == botSel ? "> " : "  ") + padB(b.name, 6) + " " +
                    padB(std::string(botEloText(b)), 14) + "  " + truncText(b.desc, 50);
                lines.push_back(i == botSel ? text(row) | bold | color(Color::CyanLight)
                                           : text(row) | dim);
            }
            lines.push_back(separator());
            lines.push_back(text("Up/Down or j/k move, Enter chooses, Esc back") | dim);
            body = vbox(std::move(lines));
        } else if (overlay == Overlay::BattlePick) {
            Elements lines;
            constexpr int kVisible = 14;
            const int count = kBotCount + 1;
            auto entryLabel = [&](int i) -> std::string {
                if (i < kBotCount)
                    return std::string(botAt(i).name) + " " + botEloText(botAt(i));
                return "Stockfish max";
            };
            lines.push_back(text("Battle - pick the two opponents") | bold |
                            color(Color::YellowLight));
            lines.push_back(text(entryLabel(battleSelW) + " (White) vs " +
                                 entryLabel(battleSelB) + " (Black) - w/b side, Enter fight") |
                            dim);
            lines.push_back(separator());
            int scroll = battleScroll;
            const int& sel = battleSide == 0 ? battleSelW : battleSelB;
            if (sel < scroll) scroll = sel;
            if (sel >= scroll + kVisible) scroll = sel - kVisible + 1;
            battleScroll = scroll;
            for (int i = scroll; i < count && i < scroll + kVisible; ++i) {
                std::string row;
                row += (battleSelW == i) ? "W>" : "  ";
                row += (battleSelB == i) ? "B>" : "  ";
                row += (i == sel) ? "> " : "   ";
                row += entryLabel(i);
                lines.push_back(i == sel ? text(row) | bold | color(Color::CyanLight)
                                         : text(row) | dim);
            }
            lines.push_back(separator());
            lines.push_back(text("j/k move, w/b side, Enter fight, Esc back") | dim);
            body = vbox(std::move(lines));
        } else if (overlay == Overlay::PuzzlePick) {
            Elements lines;
            constexpr int kVisible = 14;
            int solvedCount = 0;
            for (int i = 0; i < kPuzzleCount; ++i)
                if (puzzleSolved & (1ULL << i)) ++solvedCount;
            lines.push_back(text("Chess puzzles - 64 tactics, mates and endgames") | bold | color(Color::YellowLight));
            lines.push_back(text(std::to_string(solvedCount) + "/64 solved - Easy/Medium/Hard") | dim);
            lines.push_back(separator());
            if (puzzleSel < puzzleScroll) puzzleScroll = puzzleSel;
            if (puzzleSel >= puzzleScroll + kVisible) puzzleScroll = puzzleSel - kVisible + 1;
            for (int i = puzzleScroll; i < kPuzzleCount && i < puzzleScroll + kVisible; ++i) {
                const Puzzle& p = puzzleAt(i);
                const bool solved = (puzzleSolved & (1ULL << i)) != 0;
                std::string row = (i == puzzleSel ? "> " : "  ") +
                                  std::string("#") + (i + 1 < 10 ? "0" : "") +
                                  std::to_string(i + 1) + "  " + p.tier;
                if (std::string(p.tier) == "Easy") row += "    ";
                else if (std::string(p.tier) == "Medium") row += "  ";
                row += "  " + puzzleGoal(p) +
                       (solved ? "  [solved]" : "");
                lines.push_back(i == puzzleSel
                    ? text(row) | bold | color(Color::CyanLight)
                    : text(row) | (solved ? color(Color::GreenLight) : dim));
            }
            lines.push_back(separator());
            lines.push_back(text("j/k or Up/Down move, PgUp/PgDn page, Enter play, Esc back") | dim);
            body = vbox(std::move(lines));
        } else if (overlay == Overlay::LearnPick) {
            Elements lines;
            constexpr int kVisible = 15;
            int solvedCount = 0;
            for (int i = 0; i < kChallengeCount; ++i)
                if (learnSolved & (1ULL << i)) ++solvedCount;
            lines.push_back(text("Learn Challenges - Basics, Tactics, Endgames") | bold |
                            color(Color::YellowLight));
            lines.push_back(text(std::to_string(solvedCount) + "/" +
                                 std::to_string(kChallengeCount) +
                                 " solved - guided moves with hints and explanations") | dim);
            lines.push_back(separator());
            if (learnSel < learnScroll) learnScroll = learnSel;
            if (learnSel >= learnScroll + kVisible) learnScroll = learnSel - kVisible + 1;
            int lastTrack = -1;
            for (int i = learnScroll; i < kChallengeCount && i < learnScroll + kVisible; ++i) {
                const Challenge& c = challengeAt(i);
                const int track = challengeTrackIndex(c);
                if (track != lastTrack) {
                    lines.push_back(text("  " + challengeTrackName(track)) | bold | dim);
                    lastTrack = track;
                }
                const bool solved = (learnSolved & (1ULL << i)) != 0;
                std::string row = (i == learnSel ? "> " : "  ") +
                                  std::to_string(i + 1) + ". " + c.title +
                                  (solved ? "  [solved]" : "");
                lines.push_back(i == learnSel
                    ? text(row) | bold | color(Color::CyanLight)
                    : text(row) | (solved ? color(Color::GreenLight) : dim));
            }
            lines.push_back(separator());
            lines.push_back(text("j/k or Up/Down move, PgUp/PgDn page, Enter start, Esc back") | dim);
            body = vbox(std::move(lines));
        } else if (overlay == Overlay::Analysis) {
            auto phasePct = [](const analysis::PhaseStat& x) -> std::string {
                return x.plies
                           ? std::to_string(static_cast<int>(x.accuracy() + 0.5)) + "%"
                           : std::string("-");
            };
            auto playerLine = [&](const std::string& who,
                                  const analysis::PlayerSummary& ps,
                                  const analysis::PhaseStat& o,
                                  const analysis::PhaseStat& m,
                                  const analysis::PhaseStat& e) {
                std::ostringstream os;
                os << who << "  " << static_cast<int>(ps.accuracy() + 0.5) << "% accuracy"
                   << "  ACPL " << static_cast<int>(ps.acpl() + 0.5)
                   << "   ?!" << ps.inaccuracy << "  ?" << ps.mistake
                   << "  ??" << ps.blunder
                   << "   O " << phasePct(o) << " M " << phasePct(m)
                   << " E " << phasePct(e);
                return text(os.str());
            };
            Elements lines;
            lines.push_back(text("Game Analysis - Stockfish depth " +
                                 std::to_string(kAnalysisDepth)) |
                            bold | color(Color::YellowLight));
            lines.push_back(text(gameOver
                                     ? (resultStr.empty() ? std::string("Game over") : resultStr)
                                     : std::string("Game in progress")) | dim);
            lines.push_back(playerLine("White", analysisSummary.white,
                                       analysisSummary.openW, analysisSummary.midW,
                                       analysisSummary.endW));
            lines.push_back(playerLine("Black", analysisSummary.black,
                                       analysisSummary.openB, analysisSummary.midB,
                                       analysisSummary.endB));
            auto phaseScoreText = [](const analysis::PhaseStat& ps) -> std::string {
                int sc = analysis::skillScore(ps);
                return sc < 0 ? std::string("-") : std::to_string(sc);
            };
            auto reportRow = [&](const std::string& who, const analysis::PlayerSummary& ps,
                                 const analysis::PhaseStat& o, const analysis::PhaseStat& m,
                                 const analysis::PhaseStat& e) {
                std::ostringstream os;
                os << "Report " << who << " " << analysis::ratingLabel(ps.accuracy())
                   << "  O " << phaseScoreText(o)
                   << "  T " << analysis::tacticsScore(ps.inaccuracy, ps.mistake, ps.blunder)
                   << "  S " << phaseScoreText(m)
                   << "  E " << phaseScoreText(e);
                return text(os.str());
            };
            auto tipLine = [&](const analysis::PlayerSummary& ps,
                               const analysis::PhaseStat& o, const analysis::PhaseStat& m,
                               const analysis::PhaseStat& e) -> std::string {
                auto tips = analysis::reportTakeaways(ps, o.accuracy(), m.accuracy(),
                                                       e.accuracy());
                std::string out;
                for (const auto& tip : tips) {
                    if (!out.empty()) out += " ";
                    out += tip;
                }
                return out;
            };
            lines.push_back(reportRow("White", analysisSummary.white, analysisSummary.openW,
                                      analysisSummary.midW, analysisSummary.endW));
            lines.push_back(text("        " + truncText(tipLine(analysisSummary.white,
                                                                analysisSummary.openW,
                                                                analysisSummary.midW,
                                                                analysisSummary.endW), 66)) |
                            dim);
            lines.push_back(reportRow("Black", analysisSummary.black, analysisSummary.openB,
                                      analysisSummary.midB, analysisSummary.endB));
            lines.push_back(text("        " + truncText(tipLine(analysisSummary.black,
                                                                analysisSummary.openB,
                                                                analysisSummary.midB,
                                                                analysisSummary.endB), 66)) |
                            dim);
            if (!analysisCoach.empty())
                lines.push_back(text("Engine  " + analysisCoach) | color(Color::CyanLight));
            lines.push_back(text("Eval  " + analysisSpark) | color(Color::CyanLight));
            lines.push_back(separator());
            constexpr int kVisible = 12;
            const int n = static_cast<int>(analysisPlies.size());
            if (analysisSel < analysisScroll) analysisScroll = analysisSel;
            if (analysisSel >= analysisScroll + kVisible)
                analysisScroll = analysisSel - kVisible + 1;
            Elements mrows;
            for (int i = analysisScroll; i < n && i < analysisScroll + kVisible; ++i) {
                const analysis::Ply& p = analysisPlies[i];
                std::ostringstream os;
                os << (i == analysisSel ? "> " : "  ") << p.label;
                os << p.san << " " << analysis::verdictGlyph(p.verdict) << " " << p.evalStr;
                if ((p.verdict == analysis::Verdict::Inaccuracy ||
                     p.verdict == analysis::Verdict::Mistake ||
                     p.verdict == analysis::Verdict::Blunder) &&
                    !p.bestSan.empty() && p.bestSan != p.san)
                    os << "  (best " << p.bestSan << ")";
                Element row = text(os.str());
                switch (p.verdict) {
                    case analysis::Verdict::Blunder:
                    case analysis::Verdict::Mistake:
                        row = row | color(Color::RedLight);
                        break;
                    case analysis::Verdict::Inaccuracy:
                        row = row | color(Color::YellowLight);
                        break;
                    case analysis::Verdict::Best:
                    case analysis::Verdict::Excellent:
                        row = row | color(Color::GreenLight);
                        break;
                    default:
                        break;
                }
                mrows.push_back(i == analysisSel ? row | bold : row);
            }
            // Board preview: the position after the selected move.
            Elements mid;
            if (analysisSel + 1 < static_cast<int>(analysisFens.size())) {
                ChessBoard pb;
                if (pb.setFen(analysisFens[analysisSel + 1]))
                    mid.push_back(vbox(boardRows(pb, false)) | border);
            }
            mid.push_back(vbox(std::move(mrows)));
            lines.push_back(hbox(std::move(mid)));
            lines.push_back(separator());
            lines.push_back(text(std::to_string(n) +
                                 " moves - Up/Down or j/k: board follows, "
                                 "PgUp/PgDn, Esc: close") | dim);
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

        if (showMenu) {
            static const char* const kKeys[11] = {"1", "2", "3", "4", "5", "6",
                                                   "d", "s", "C", "?", "q"};
            int solvedPz = 0;
            for (int i = 0; i < kPuzzleCount; ++i)
                if (puzzleSolved & (1ULL << i)) ++solvedPz;
            int solvedLearn = 0;
            for (int i = 0; i < kChallengeCount; ++i)
                if (learnSolved & (1ULL << i)) ++solvedLearn;
            auto padM = [](std::string s, size_t w) {
                if (s.size() < w) s.append(w - s.size(), ' ');
                return s;
            };
            Elements mlines;
            mlines.push_back(text("♞  PlusaChess") | bold | color(Color::GreenLight));
            mlines.push_back(text("Play · Train · Analyse") | dim);
            mlines.push_back(separator());
            auto section = [&](const char* label) {
                mlines.push_back(text(std::string(" ") + label) | bold | color(Color::YellowLight));
            };
            auto row = [&](int idx, const std::string& label, const std::string& detail) {
                std::string s = " " + std::string(kKeys[idx]) + "  " + padM(label, 17) +
                                " " + detail;
                s = truncText(s, 52);
                Element e = text(s);
                if (idx == menuSel)
                    e = e | bold | color(Color::Black) | bgcolor(Color::GreenLight);
                else
                    e = e | color(Color::GrayLight);
                mlines.push_back(e);
            };
            section("PLAY");
            row(0, "Play on Person", "two players, one keyboard");
            row(1, "Play a Bot", std::string(botAt(botIdx).name) + " - " + botEloText(botAt(botIdx)));
            row(2, "Blindfold", "board hidden, type moves");
            row(3, "Battle", "watch two opponents play");
            mlines.push_back(separator());
            section("TRAIN");
            row(4, "Puzzles", std::to_string(solvedPz) + "/" + std::to_string(kPuzzleCount) + " solved");
            row(5, "Learn", std::to_string(solvedLearn) + "/" + std::to_string(kChallengeCount) + " solved");
            mlines.push_back(separator());
            section("OPTIONS");
            row(6, "Pick opponent", std::string(botAt(botIdx).name) + " " + botEloText(botAt(botIdx)));
            row(7, "Settings", "theme, side, clock, coach");
            row(8, "Coach", coachOn ? "on - live Stockfish feedback" : "off");
            row(9, "Help", "controls & rules");
            row(10, "Quit", "leave PlusaChess");
            std::string hint = (statusMsg == kMenuMsg)
                ? std::string("Choose a mode - Up/Down + Enter, or press a number.")
                : statusMsg;
            Element hintEl = text(truncText(hint, 76)) | center | dim;
            if (moveError) hintEl = text(truncText(hint, 76)) | center | color(Color::RedLight) | bold;
            return vbox({
                       text(""),
                       vbox(std::move(mlines)) | border | size(WIDTH, EQUAL, 60) | center,
                       text(""),
                       hintEl,
                       text("Tip: " + truncText(tipMsg, 64)) | center | dim,
                   }) | center;
        }

        Side stm = board.sideToMove();

        std::string modeStr = (mode == Mode::PassAndPlay)
            ? "Play on Person"
            : (mode == Mode::VsAI)
                  ? (blind ? std::string("Blindfold")
                           : std::string("vs ") + botAt(botIdx).name)
            : (mode == Mode::Puzzle)
                  ? std::string("Puzzle #") + std::to_string(puzzleIdx + 1) + " (" +
                        puzzleAt(puzzleIdx).tier + ")"
            : (mode == Mode::Learn)
                  ? std::string("Learn #") + std::to_string(learnIdx + 1) + " (" +
                        challengeAt(learnIdx).track + ")"
                  : std::string("Battle: ") + battleLabel(battleWhite) + " (White) vs " +
                        battleLabel(battleBlack) + " (Black)";

        Element boardEl;
        if (blind) {
            // Blindfold: the board stays hidden; the move list and the status
            // announcements carry the game.
            boardEl = vbox({
                          text("BLINDFOLD") | bold | center | color(Color::RedLight),
                          text(""),
                          text("The board is hidden - play from memory.") | center,
                          text("Type moves like e2e4, then press Enter.") | center,
                          text("Every move is announced in the status line.") | center | dim,
                          text("The move list on the right stays visible.") | center | dim,
                      }) | border | center;
        } else {
            Elements bord = boardRows(board, true);
            const Side topSide = boardFlipped ? Side::White : Side::Black;
            const Side bottomSide = boardFlipped ? Side::Black : Side::White;
            bord.insert(bord.begin(), playerBar(topSide));
            bord.push_back(playerBar(bottomSide));
            boardEl = vbox(std::move(bord)) | border | center;
        }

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
        // unclipped; board (44) + panel (18) still fits 80 columns.
        Element panel = vbox(std::move(mlines)) | border | size(WIDTH, EQUAL, 18);

        Element mainRow = hbox({boardEl, panel}) | center;

        // Status bar.
        Element footer;
        const std::string spin =
            ai->busy.load() ? spinGlyph(spinFrame) + " " : std::string();
        if (showMenu) {
            footer = vbox({text(spin + statusMsg) | center | dim,
                           text(std::string("[s] Settings · [d] Bots · [C] Coach: ") +
                                (coachOn ? "on" : "off")) | center | dim,
                           text("Tip: " + tipMsg) | center | dim});
        } else if (gameOver && ai->busy.load()) {
            // Analysis of a finished game: keep the progress visible instead
            // of the static result line (it looked hung without this).
            footer = text(spin + statusMsg) | center | color(Color::CyanLight) | bold;
        } else if (gameOver) {
            // Result lives in the GAME OVER banner above; here only the keys.
            const bool learnOver = mode == Mode::Learn;
            Elements goFoot = {
                text(learnOver
                         ? "[n]ext [r]etry [p]ick [m]enu [F]FEN [q]uit"
                     : mode == Mode::Puzzle
                         ? "[n]ext [r]etry [p]ick [m]enu [F]FEN [A]nalyse [q]uit"
                         : "[r]ematch [m]enu [u]ndo [p]PGN [F]FEN [A]nalyse [q]uit") |
                    center | color(Color::RedLight) | bold,
                text("c inside PGN/FEN copies & closes") | center | dim,
            };
            if (learnOver && !statusMsg.empty()) {
                Elements ex;
                for (auto ln : textLines(wrapText("  " + statusMsg, 78)))
                    ex.push_back(ln | center | dim);
                goFoot.insert(goFoot.begin() + 1, ex.begin(), ex.end());
            }
            if (!botChat.empty()) goFoot.insert(goFoot.begin() + 1,
                                               text("  " + botChat) | center | dim);
            footer = vbox(std::move(goFoot));
        } else if (awaitingPromotion) {
            footer = text(statusMsg) | center | color(Color::YellowLight) | bold;
        } else {
            // Keep the status line inside 80 columns: when the message plus
            // the mode/input furniture is too wide, give the message its own
            // full line (truncated). A bare hbox overlapped the prefix with
            // the message (the quit prompt read "MoQuit this game? Press...").
            const std::string prefix = " " + modeStr + " | Move " +
                                       std::to_string(board.fullmoveNumber()) + " | ";
            const std::string inputStr =
                (mode == Mode::Battle) ? std::string()
                : inputBuf.empty() ? " arrows/e2e4_" : inputBuf + "_";
            const std::string shown = spin + statusMsg;
            constexpr size_t kFrameCols = 78;
            auto stateEl = [&](const std::string& msg, bool clip) -> Element {
                const std::string out = clip ? truncText(msg, kFrameCols) : msg;
                if (moveError) return text(out) | color(Color::RedLight) | bold;
                if (board.isCheck(stm)) return text(out) | color(Color::YellowLight) | bold;
                return text(out) | dim;
            };
            auto inputEl = [&]() -> Element {
                if (mode == Mode::Battle)
                    return text("");
                return inputBuf.empty() ? text(" arrows/e2e4_") | dim
                                        : text(inputBuf + "_") | color(Color::CyanLight);
            };
            Element statusLine;
            if (textWidth(prefix) + textWidth(shown) + textWidth(inputStr) <= kFrameCols) {
                statusLine = hbox({text(prefix) | dim, stateEl(shown, false), inputEl()});
            } else {
                statusLine = vbox({stateEl(shown, true), hbox({text(prefix) | dim, inputEl()})});
            }
            Element hintLine =
                (mode == Mode::Battle && !gameOver)
                    ? text(" [?]help [l]FEN [p/F]PGN [A]nalyse [r]estart [s]stop [q]uit") | dim
                : (mode == Mode::Learn)
                      ? text(" [?]help [H]int [r]etry [p]ick [n]ext [m]enu [q]uit") | dim
                : (mode == Mode::Puzzle)
                      ? text(" [?]help [r]etry [p]ick [n]ext [m]enu [q]uit") | dim
                : (mode == Mode::PassAndPlay)
                      ? text(" [?]help [C]oach [v]rotate [H]hint [u/U]undo [l]FEN [p/F]PGN [A]nalyse [r]eset [s]resign [q]uit") | dim
                : text(" [?]help [C]oach [H]hint [u/U]undo [l]FEN [p/F]PGN [A]nalyse [r]eset [s]resign [q]uit") |
                      dim;
            Elements foot = {statusLine};
            if (!botChat.empty()) foot.push_back(text("  " + botChat) | dim);
            if ((coachOn || !coachMsg.empty()) && mode != Mode::Battle) {
                Element cl = text(truncText("  " + std::string(coachAt(coachIdx).name) + ": " +
                                                coachMsg,
                                            78));
                if (coachMsg.rfind("??", 0) == 0 || coachMsg.rfind("?", 0) == 0 ||
                    coachMsg.find("Blunder") != std::string::npos ||
                    coachMsg.find("Mistake") != std::string::npos)
                    cl = cl | color(Color::RedLight);
                else if (coachMsg.find("Inaccuracy") != std::string::npos)
                    cl = cl | color(Color::YellowLight);
                else if (!coachMsg.empty())
                    cl = cl | color(Color::GreenLight);
                else
                    cl = cl | dim;
                foot.push_back(cl);
            }
            foot.push_back(hintLine);
            footer = vbox(std::move(foot));
        }

        Elements content;
        content.push_back(text("♞ PlusaChess ♞") | bold | center | color(Color::YellowLight));
        content.push_back(separator());
        content.push_back(mainRow);
        {
            std::string info;
            const std::string opening = openingName(sans);
            if (!opening.empty()) info += "Opening: " + opening;
            const bool timed = (mode == Mode::PassAndPlay || mode == Mode::VsAI) &&
                               (clockMs[0] > 0 || clockMs[1] > 0);
            if (timed) {
                if (!info.empty()) info += "   ";
                info += "White " + formatClockMs(clockMs[0]) + "  Black " +
                        formatClockMs(clockMs[1]) + "  (" +
                        timeControlAt(timeIdx).label + ")";
            }
            if (!info.empty())
                content.push_back(text(" " + truncText(info, 76) + " ") | center | dim);
        }
        if (gameOver)
            content.push_back(text(" GAME OVER: " + resultStr +
                                   (copyHint.empty() ? "" : " | " + copyHint) +
                                   " ") |
                              bold | color(Color::RedLight) | border | center);
        content.push_back(footer);
        return vbox(std::move(content)) | center;
    });

    auto component = CatchEvent(renderer, [&](Event event) {
        // --- Async AI results land here; the main thread applies them ------
        if (event == Event::Custom) {
            syncClock();
            if (ai->busy.load() || coach->busy.load()) ++spinFrame;
            {
                bool cDone = false;
                std::string cLine;
                {
                    std::lock_guard<std::mutex> lk(coach->mtx);
                    if (coach->done) {
                        cDone = true;
                        cLine = coach->line;
                        coach->done = false;
                    }
                }
                if (cDone) {
                    coachMsg = cLine;
                    if (coachJob->pending) launchCoach();
                }
            }
            if (pendingHint) {  // deferred hint search; its status rendered first
                pendingHint = false;
                ai->busy = false;
                runHint();
                return true;
            }
            if (pendingBattle) {  // deferred battle engine move; status rendered
                pendingBattle = false;
                if (battleAbort) {
                    battleAbort = false;
                    ai->busy = false;
                    return true;
                }
                ai->busy = false;
                runBattleMove();
                return true;
            }
            if (pendingPuzzle) {  // deferred forced reply in a puzzle line
                pendingPuzzle = false;
                ai->busy = false;
                runPuzzleReply();
                return true;
            }
            if (pendingLearn) {  // deferred forced reply in a learn line
                pendingLearn = false;
                ai->busy = false;
                runLearnReply();
                return true;
            }
            if (pendingAi) {  // deferred VsAI think; its status already rendered
                pendingAi = false;
                ai->busy = false;
                if (gameOver) return true;  // clock may have flagged meanwhile
                runVsAiMove();
                return true;
            }
            bool done = false;
            int phase = 0;
            std::string text, err, progress;
            std::vector<analysis::Ply> plies;
            std::vector<std::string> fens;
            analysis::Summary summary;
            std::string spark;
            std::string coach;
            {
                std::lock_guard<std::mutex> lk(ai->mtx);
                progress = ai->progress;  // analysis ticks arrive without done
                phase = ai->phase;        // ticks need it too, not just results
                if (ai->done) {
                    done = true;
                    text = ai->text;
                    err = ai->err;
                    plies = ai->plies;
                    fens = ai->fens;
                    summary = ai->summary;
                    spark = ai->spark;
                    coach = ai->coach;
                    ai->done = false;
                    ai->text.clear();
                    ai->err.clear();
                    ai->plies.clear();
                    ai->fens.clear();
                    ai->progress.clear();
                    ai->spark.clear();
                    ai->coach.clear();
                }
            }
            if (phase == 3 && !done) {
                // Analysis progress tick: keep the status line alive.
                if (!progress.empty()) statusMsg = progress;
                return true;
            }
            if (!done) return true;
            ai->busy = false;
            if (phase == 4) {  // clipboard handoff finished on the worker
                copyHint = text;
                statusMsg = copyHint;
                moveError = false;
                return true;
            }
            if (phase == 3) {
                if (!err.empty()) {
                    statusMsg = "Analysis failed: " + err;
                    moveError = true;
                    return true;
                }
                analysisPlies = std::move(plies);
                analysisFens = std::move(fens);
                analysisSummary = summary;
                analysisSpark = spark;
                analysisCoach = std::move(coach);
                analysisSel = 0;
                analysisScroll = 0;
                overlay = Overlay::Analysis;
                return true;
            }
        }
        // Battle: [s] stops the watch even mid-think; the abort flag keeps a
        // reply already in flight from landing on the stopped board.
        if (mode == Mode::Battle && event == Event::Character('s')) {
            battleAbort = true;
            resetGameState();
            showMenu = true;
            statusMsg = std::string("Battle stopped. ") + kMenuMsg;
            refreshTip();
            return true;
        }
        if (mode == Mode::Battle && !gameOver && event == Event::Character('r')) {
            battleAbort = true;  // a reply in flight must not land on the reset
            startNewGame();
            return true;
        }
        // While a worker is in flight, swallow the keys that would race its
        // pending result (board/mode/history changes). Viewing, typed moves
        // (turn-gated anyway) and q stay live.
        if (ai->busy &&
            (event == Event::Character('r') || event == Event::Character('u') ||
             event == Event::Character('U') || event == Event::Character('l') ||
             event == Event::Character('s') || event == Event::Character('1') ||
             event == Event::Character('2') ||
             event == Event::Character('3') || event == Event::Character('4') ||
             event == Event::Character('5') || event == Event::Character('6'))) {
            if (mode == Mode::Battle) {
                statusMsg = "Keys wait - " + battleLabel(battleOpp()) + " is thinking.";
                moveError = true;
            }
            return true;
        }
        // --- Overlay open: it owns all input ------------------------------
        if (overlay != Overlay::None) {
            if (overlay == Overlay::LoadFen) {
                if (event == Event::Return) {
                    ChessBoard loaded;  // validate on a copy; keep board on failure
                    if (loaded.setFen(fenBuf)) {
                        board = loaded;
                        captureBaseline();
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
                        resetClock();
                        overlay = Overlay::None;
                        // A loaded position can be check/mate/draw already.
                        postMoveStatus();
                        if (mode == Mode::PassAndPlay && pppRotate)
                            boardFlipped = (board.sideToMove() == Side::Black);
                        if (!gameOver) {
                            statusMsg += " (FEN loaded)";
                            // Vs AI with Black to move: let the AI reply,
                            // otherwise the game would wait on nobody.
                            if (mode == Mode::Battle)
                                maybeBattle();
                            else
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
            if (overlay == Overlay::PuzzlePick) {
                if (event == Event::ArrowUp || event == Event::Character('k')) {
                    if (puzzleSel > 0) --puzzleSel;
                    return true;
                }
                if (event == Event::ArrowDown || event == Event::Character('j')) {
                    if (puzzleSel + 1 < kPuzzleCount) ++puzzleSel;
                    return true;
                }
                if (event == Event::PageUp) {
                    puzzleSel = puzzleSel - 14 > 0 ? puzzleSel - 14 : 0;
                    return true;
                }
                if (event == Event::PageDown) {
                    puzzleSel = puzzleSel + 14 < kPuzzleCount - 1 ? puzzleSel + 14 : kPuzzleCount - 1;
                    return true;
                }
                if (event == Event::Return) {
                    overlay = Overlay::None;
                    startPuzzle(puzzleSel);
                    return true;
                }
                if (event == Event::Escape) {
                    overlay = Overlay::None;
                    showMenu = true;
                    statusMsg = kMenuMsg;
                    return true;
                }
                return true;
            }
            if (overlay == Overlay::LearnPick) {
                if (event == Event::ArrowUp || event == Event::Character('k')) {
                    if (learnSel > 0) --learnSel;
                    return true;
                }
                if (event == Event::ArrowDown || event == Event::Character('j')) {
                    if (learnSel + 1 < kChallengeCount) ++learnSel;
                    return true;
                }
                if (event == Event::PageUp) {
                    learnSel = learnSel - 14 > 0 ? learnSel - 14 : 0;
                    return true;
                }
                if (event == Event::PageDown) {
                    learnSel = learnSel + 14 < kChallengeCount - 1 ? learnSel + 14 : kChallengeCount - 1;
                    return true;
                }
                if (event == Event::Return) {
                    overlay = Overlay::None;
                    startLearn(learnSel);
                    return true;
                }
                if (event == Event::Escape) {
                    overlay = Overlay::None;
                    showMenu = true;
                    statusMsg = kMenuMsg;
                    return true;
                }
                return true;
            }
            if (overlay == Overlay::BattlePick) {
                const int count = kBotCount + 1;
                auto getEntry = [&](int i) -> BOpp {
                    BOpp e;
                    if (i < kBotCount) {
                        e.kind = 0;
                        e.botIdx = i;
                    } else {
                        e.kind = 1;
                    }
                    return e;
                };
                int& sel = battleSide == 0 ? battleSelW : battleSelB;
                if (event == Event::ArrowUp || event == Event::Character('k')) {
                    if (sel > 0) --sel;
                    return true;
                }
                if (event == Event::ArrowDown || event == Event::Character('j')) {
                    if (sel + 1 < count) ++sel;
                    return true;
                }
                if (event == Event::PageUp) {
                    sel = sel - 14 > 0 ? sel - 14 : 0;
                    return true;
                }
                if (event == Event::PageDown) {
                    sel = sel + 14 < count - 1 ? sel + 14 : count - 1;
                    return true;
                }
                if (event == Event::Character('w')) battleSide = 0;
                if (event == Event::Character('b')) battleSide = 1;
                if (event == Event::Tab) battleSide = 1 - battleSide;
                if (event == Event::Return && count > 0) {
                    if (battleSelW >= count) battleSelW = count - 1;
                    if (battleSelB >= count) battleSelB = count - 1;
                    battleWhite = getEntry(battleSelW);
                    battleBlack = getEntry(battleSelB);
                    mode = Mode::Battle;
                    blind = false;
                    humanSide = Side::White;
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
            if (overlay == Overlay::BotPick) {
                const int count = kBotCount;
                if (event == Event::ArrowUp || event == Event::Character('k')) {
                    if (botSel > 0) --botSel;
                    return true;
                }
                if (event == Event::ArrowDown || event == Event::Character('j')) {
                    if (botSel + 1 < count) ++botSel;
                    return true;
                }
                if (event == Event::PageUp) {
                    botSel = botSel - 14 > 0 ? botSel - 14 : 0;
                    return true;
                }
                if (event == Event::PageDown) {
                    botSel = botSel + 14 < count - 1 ? botSel + 14 : count - 1;
                    return true;
                }
                if (event == Event::Return) {
                    botIdx = botSel;
                    saveBot(botIdx);
                    overlay = Overlay::None;
                    showMenu = true;
                    statusMsg = kMenuMsg + std::string(" - opponent: ") +
                                botAt(botIdx).name;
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
            if (overlay == Overlay::Analysis) {
                const int n = static_cast<int>(analysisPlies.size());
                if (event == Event::ArrowUp || event == Event::Character('k')) {
                    if (analysisSel > 0) --analysisSel;
                    return true;
                }
                if (event == Event::ArrowDown || event == Event::Character('j')) {
                    if (analysisSel + 1 < n) ++analysisSel;
                    return true;
                }
                if (event == Event::PageUp) {
                    analysisSel = analysisSel - 13 > 0 ? analysisSel - 13 : 0;
                    return true;
                }
                if (event == Event::PageDown) {
                    analysisSel = analysisSel + 13 < n - 1
                                      ? analysisSel + 13
                                      : (n > 0 ? n - 1 : 0);
                    return true;
                }
                if (event == Event::Escape || event == Event::Return) {
                    overlay = Overlay::None;
                    return true;
                }
                return true;  // swallow the rest while reviewing
            }
            if (overlay == Overlay::Settings) {
                if (event == Event::Escape) {
                    overlay = Overlay::None;
                    return true;
                }
                if (event == Event::Character('t')) {
                    themeIdx = (themeIdx + 1) % kThemeCount;
                    saveTheme(themeIdx);
                    return true;
                }
                // Ungated at the menu: flip is a display preference;
                // the P&P gate lives in the in-game handler.
                if (event == Event::Character('v')) {
                    boardFlipped = !boardFlipped;
                    return true;
                }
                if (event == Event::Character('c')) {
                    humanSide = (humanSide == Side::White) ? Side::Black : Side::White;
                    saveSide(humanSide == Side::Black ? 1 : 0);
                    return true;
                }
                if (event == Event::Character('C')) {
                    coachOn = !coachOn;
                    saveCoach(coachOn ? 1 : 0);
                    if (!coachOn) coachMsg.clear();
                    return true;
                }
                if (event == Event::Character('k')) {
                    coachIdx = (coachIdx + 1) % kCoachCount;
                    saveCoachIdx(coachIdx);
                    return true;
                }
                if (event == Event::Character('o')) {
                    timeIdx = (timeIdx + 1) % timeControlCount();
                    saveTimeControlIdx(timeIdx);
                    return true;
                }
                overlay = Overlay::None;  // any other key closes
                return true;
            }
            if ((overlay == Overlay::Pgn || overlay == Overlay::Fen) &&
                event == Event::Character('c')) {
                if (ai->busy) {
                    copyHint = "Still busy - try c again in a moment.";
                    return true;
                }
                if (overlay == Overlay::Pgn)
                    launchCopy("last.pgn", buildPgnDoc(), "PGN");
                else
                    launchCopy("last.fen", board.fullFen(), "FEN");
                return true;
            }
            // Help / PGN / FEN: any key closes the overlay.
            if (overlay == Overlay::Pgn || overlay == Overlay::Fen)
                copyHint.clear();  // clear a busy note; keep a finished copy result
            overlay = Overlay::None;
            return true;
        }

        // Quit (blocked while a promotion choice is pending). A game with
        // moves in progress asks first, so a stray q can't throw it away;
        // any other key disarms the prompt. Menu and game-over quit at once.
        if (event == Event::Character('q') && !awaitingPromotion) {
            if (!showMenu && !gameOver && !sans.empty() && !confirmQuit) {
                confirmQuit = true;
                statusMsg = "Quit this game? Press q again to exit - any other key keeps playing.";
                moveError = false;
                return true;
            }
            screen.ExitLoopClosure()();
            return true;
        }
        if (confirmQuit) confirmQuit = false;

        // --- Mode menu -----------------------------------------------------
        if (showMenu) {
            constexpr int kMenuItems = 11;
            if (event == Event::ArrowUp || event == Event::Character('k')) {
                menuSel = (menuSel + kMenuItems - 1) % kMenuItems;
                return true;
            }
            if (event == Event::ArrowDown || event == Event::Character('j')) {
                menuSel = (menuSel + 1) % kMenuItems;
                return true;
            }
            if (event == Event::Return) {
                switch (menuSel) {
                    case 0: mode = Mode::PassAndPlay; blind = false; startNewGame(); break;
                    case 1: mode = Mode::VsAI; blind = false; startNewGame(); break;
                    case 2: mode = Mode::VsAI; blind = true; startNewGame(); break;
                    case 3:
                        if (!ai->busy) {
                            battleSelW = 0;
                            battleSelB = 1;
                            battleSide = 0;
                            battleScroll = 0;
                            overlay = Overlay::BattlePick;
                        }
                        break;
                    case 4:
                        if (!ai->busy) {
                            puzzleSel = puzzleIdx;
                            puzzleScroll = 0;
                            overlay = Overlay::PuzzlePick;
                        }
                        break;
                    case 5:
                        if (!ai->busy) {
                            learnSel = learnIdx;
                            learnScroll = 0;
                            overlay = Overlay::LearnPick;
                        }
                        break;
                    case 6:
                        botSel = botIdx;
                        botScroll = 0;
                        overlay = Overlay::BotPick;
                        break;
                    case 7: overlay = Overlay::Settings; break;
                    case 8:
                        coachOn = !coachOn;
                        saveCoach(coachOn ? 1 : 0);
                        if (!coachOn) coachMsg.clear();
                        statusMsg = coachOn
                            ? "Coach on - get live Stockfish feedback on each move."
                            : "Coach off.";
                        moveError = false;
                        break;
                    case 9: overlay = Overlay::Help; break;
                    case 10: screen.ExitLoopClosure()(); break;
                }
                return true;
            }
            if (event == Event::Character('?') || event == Event::F1) {
                overlay = Overlay::Help;
                return true;
            }
            if (event == Event::Character('s')) {
                overlay = Overlay::Settings;
                return true;
            }
            if (event == Event::Character('d')) {
                botSel = botIdx;
                botScroll = 0;
                overlay = Overlay::BotPick;
                return true;
            }
            if (event == Event::Character('1')) {
                mode = Mode::PassAndPlay;
                blind = false;
                startNewGame();
                return true;
            }
            if (event == Event::Character('2')) {
                mode = Mode::VsAI;
                blind = false;
                startNewGame();
                return true;
            }
            if (event == Event::Character('3')) {
                mode = Mode::VsAI;
                blind = true;  // startNewGame's engine gate bounces if missing
                startNewGame();
                return true;
            }
            if (event == Event::Character('4')) {
                if (ai->busy) return true;
                battleSelW = 0;
                battleSelB = 1;
                battleSide = 0;
                battleScroll = 0;
                overlay = Overlay::BattlePick;
                return true;
            }
            if (event == Event::Character('5')) {
                if (ai->busy) return true;
                puzzleSel = puzzleIdx;
                puzzleScroll = 0;
                overlay = Overlay::PuzzlePick;
                return true;
            }
            if (event == Event::Character('6')) {
                if (ai->busy) return true;
                learnSel = learnIdx;
                learnScroll = 0;
                overlay = Overlay::LearnPick;
                return true;
            }
            if (event == Event::Character('C')) {
                coachOn = !coachOn;
                saveCoach(coachOn ? 1 : 0);
                if (!coachOn) coachMsg.clear();
                statusMsg = coachOn ? "Coach on - get live Stockfish feedback on each move."
                                    : "Coach off.";
                moveError = false;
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
        if (event == Event::Character('p')) {
            copyHint.clear();
            if (mode == Mode::Puzzle) {
                puzzleSel = puzzleIdx;
                puzzleScroll = 0;
                overlay = Overlay::PuzzlePick;
            } else if (mode == Mode::Learn) {
                learnSel = learnIdx;
                learnScroll = 0;
                overlay = Overlay::LearnPick;
            } else {
                overlay = Overlay::Pgn;
            }
            return true;
        }
        if (event == Event::Character('F')) { copyHint.clear(); overlay = Overlay::Fen; return true; }
        if (event == Event::Character('A')) return tryAnalyse();
        if (event == Event::Character('l')) { fenBuf.clear(); overlay = Overlay::LoadFen; return true; }
        if (event == Event::Character('u')) {
            if (mode == Mode::Battle && !gameOver) {
                statusMsg = "Undo is off while the battle plays.";
                moveError = true;
                return true;
            }
            if (mode == Mode::Puzzle && !gameOver) {
                statusMsg = "Undo is off in puzzles - [r]etry instead.";
                moveError = true;
                return true;
            }
            if (mode == Mode::Learn && !gameOver) {
                statusMsg = "Undo is off in Learn - [r]etry instead.";
                moveError = true;
                return true;
            }
            undo();
            return true;
        }
        if (event == Event::Character('U')) {
            if (mode == Mode::Battle && !gameOver) {
                statusMsg = "Redo is off while the battle plays.";
                moveError = true;
                return true;
            }
            if (mode == Mode::Puzzle && !gameOver) {
                statusMsg = "Redo is off in puzzles.";
                moveError = true;
                return true;
            }
            if (mode == Mode::Learn && !gameOver) {
                statusMsg = "Redo is off in Learn.";
                moveError = true;
                return true;
            }
            redo();
            return true;
        }
        if ((mode == Mode::Battle || mode == Mode::Puzzle || mode == Mode::Learn) &&
            !gameOver && event == Event::Character('m')) {
            showMenu = true;
            statusMsg = kMenuMsg;
            refreshTip();
            return true;
        }
        // Flip and theme are display preferences: keep them live on game over
        // too (they used to fall through to the game-over guard and vanish).
        // Key 'v', NOT 'f' - 'f' is a move character (f2f3 used to lose its f).
        if (event == Event::Character('v')) {
            if (mode == Mode::PassAndPlay) {
                pppRotate = !pppRotate;
                statusMsg = pppRotate ? "Rotate board on - turns after each move."
                                      : "Rotate board off - v flips by hand.";
            } else {
                statusMsg = "Flip is for Play on Person.";
            }
            moveError = false;
            return true;
        }
        if (event == Event::Character('t')) {
            themeIdx = (themeIdx + 1) % kThemeCount;
            saveTheme(themeIdx);
            statusMsg = std::string("Board theme: ") + themeAt(themeIdx).name;
            moveError = false;
            return true;
        }

        // --- Game over ------------------------------------------------------
        if (gameOver) {
            if (mode == Mode::Puzzle) {
                if (event == Event::Character('r')) { startPuzzle(puzzleIdx); return true; }
                if (event == Event::Character('n')) { startPuzzle((puzzleIdx + 1) % kPuzzleCount); return true; }
                if (event == Event::Character('p')) {
                    puzzleSel = puzzleIdx;
                    puzzleScroll = 0;
                    overlay = Overlay::PuzzlePick;
                    return true;
                }
            }
            if (mode == Mode::Learn) {
                if (event == Event::Character('r')) { startLearn(learnIdx); return true; }
                if (event == Event::Character('n')) {
                    startLearn((learnIdx + 1) % kChallengeCount);
                    return true;
                }
                if (event == Event::Character('p')) {
                    learnSel = learnIdx;
                    learnScroll = 0;
                    overlay = Overlay::LearnPick;
                    return true;
                }
            }
            if (event == Event::Character('r')) { startNewGame(); return true; }
            if (event == Event::Character('m')) {
                showMenu = true;
                statusMsg = kMenuMsg;
                refreshTip();
                return true;
            }
            // Lowercase 'a' is an a-file move character during play, but on
            // game over no moves can be typed - alias it to analysis here.
            if (event == Event::Character('a')) return tryAnalyse();
            return false;
        }

        // --- In-game commands ------------------------------------------------
        // Hint (uppercase H): lowercase h is the h-file in typed moves, so
        // the hint key must never be lowercase.
        if (event == Event::Character('H')) {
            if (mode == Mode::Battle) {
                statusMsg = "Hints are off while the battle plays.";
                moveError = true;
                return true;
            }
            if (mode == Mode::Puzzle) {
                statusMsg = "No hints in puzzle mode - [r]etry or [p]ick another.";
                moveError = true;
                return true;
            }
            if (mode == Mode::Learn) {
                const Challenge& c = challengeAt(learnIdx);
                if (learnHintsShown >= kChallengeHintCount) {
                    statusMsg = "All hints shown - try the move, [r]etry or [p]ick another.";
                    moveError = false;
                    return true;
                }
                const std::string h = c.hints[learnHintsShown];
                ++learnHintsShown;
                statusMsg = "Hint (" + std::to_string(learnHintsShown) + "/" +
                            std::to_string(kChallengeHintCount) + "): " + h;
                moveError = false;
                return true;
            }
            if (ai->busy) return true;
            if (stockfishExe.empty()) {
                statusMsg = "Hints need Stockfish - run 'make engine' (or pkg install stockfish).";
                moveError = true;
                return true;
            }
            ai->busy = true;
            pendingHint = true;
            statusMsg = "Stockfish is looking for a hint...";
            moveError = false;
            startHeartbeat();
            screen.PostEvent(Event::Custom);
            return true;
        }
        if (event == Event::Character('r')) {
            if (mode == Mode::Puzzle) startPuzzle(puzzleIdx);
            else if (mode == Mode::Learn) startLearn(learnIdx);
            else startNewGame();
            return true;
        }
        if (event == Event::Character('C')) {
            if (mode == Mode::Battle || mode == Mode::Puzzle ||
                mode == Mode::Learn || blind) {
                statusMsg = "Coach is for Play on Person and vs Bot games.";
                moveError = true;
                return true;
            }
            coachOn = !coachOn;
            saveCoach(coachOn ? 1 : 0);
            if (!coachOn) coachMsg.clear();
            statusMsg = coachOn
                ? "Coach on - live Stockfish feedback after each move."
                : "Coach off.";
            moveError = false;
            return true;
        }
        // Resign: current side concedes, board resets, back to the mode menu.
        if (event == Event::Character('s')) {
            resetGameState();
            showMenu = true;
            if (mode == Mode::Puzzle)
                statusMsg = std::string("Puzzle stopped. ") + kMenuMsg;
            else if (mode == Mode::Learn)
                statusMsg = std::string("Learn stopped. ") + kMenuMsg;
            else
                statusMsg = std::string("Game resigned. ") + kMenuMsg;
            refreshTip();
            return true;
        }

        // (v flip and t theme live above, before the game-over guard.)

        // Blindfold has no visible board: arrows would be invisible.
        if (blind && (event == Event::ArrowLeft || event == Event::ArrowRight ||
                      event == Event::ArrowUp || event == Event::ArrowDown)) {
            statusMsg = "Blindfold: arrows are off - type your moves (e2e4).";
            moveError = false;
            return true;
        }

        // --- Cursor movement (switches to cursor input, drops typed move) ---
        // Arrow directions follow the display, so they invert when flipped.
        if (event == Event::ArrowLeft) {
            cursor.col = boardFlipped ? std::min(7, cursor.col + 1)
                                      : std::max(0, cursor.col - 1);
            inputBuf.clear();
            moveError = false;
            return true;
        }
        if (event == Event::ArrowRight) {
            cursor.col = boardFlipped ? std::max(0, cursor.col - 1)
                                      : std::min(7, cursor.col + 1);
            inputBuf.clear();
            moveError = false;
            return true;
        }
        if (event == Event::ArrowUp) {
            cursor.row = boardFlipped ? std::min(7, cursor.row + 1)
                                      : std::max(0, cursor.row - 1);
            inputBuf.clear();
            moveError = false;
            return true;
        }
        if (event == Event::ArrowDown) {
            cursor.row = boardFlipped ? std::max(0, cursor.row - 1)
                                      : std::min(7, cursor.row + 1);
            inputBuf.clear();
            moveError = false;
            return true;
        }

        // --- Enter: submit typed move, or act on the cursor square ---------
        // Enter arrives as Event::Return (not a '\n' character).
        if (event == Event::Return) {
            if (!inputBuf.empty()) {
                if (!humanToMove()) {
                    statusMsg = aiWaitMsg();
                    moveError = false;
                    inputBuf.clear();
                    return true;
                }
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
            if (blind) {
                statusMsg = "Blindfold: type your moves (e2e4) and press Enter.";
                moveError = false;
                return true;
            }
            return cursorAction();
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

    // 200 ms clock tick: keeps the chess clock counting down without waiting
    // for input. Exits through the same loopOpen gate as the other workers.
    std::thread([ai, screenPtr = &screen] {
        while (true) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            std::lock_guard<std::mutex> lk(ai->mtx);
            if (!ai->loopOpen) return;
            screenPtr->PostEvent(Event::Custom);
        }
    }).detach();
    screen.Loop(component);
    // Close the worker-post gate before the screen can die: a late worker
    // sees loopOpen == false and never touches a destroyed screen.
    {
        std::lock_guard<std::mutex> lk(ai->mtx);
        ai->loopOpen = false;
    }
    {
        std::lock_guard<std::mutex> lk(coach->mtx);
        coach->loopOpen = false;
    }
    return 0;
}