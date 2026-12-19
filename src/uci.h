#pragma once
// Stockfish bridge for PlusaChess: spawns an external UCI engine as a
// subprocess and talks to it over stdin/stdout pipes. The engine IS the vs
// opponent (rules come from the vendored chess-library, so Pass & Play works
// without it). Binary lookup order: $PLUSACHESS_STOCKFISH, then PATH, then
// the bundled engines/<platform>/ copy placed by 'make engine' (or the
// install-prefix copy under lib/plusachess/).
//
// License: Stockfish is GPLv3. Spawning it as a separate process and talking
// UCI keeps PlusaChess (MIT) a separate work — never vendor, link, or modify
// engine code here; 'make engine' fetches the unmodified official build.
//
// Protocol (UCI): uci -> uciok, isready -> readyok, per move
// "position fen <fen>" + "go movetime <ms>" -> info lines ... -> "bestmove
// e2e4 [ponder ..]". The engine exits cleanly on stdin EOF; we still send
// "quit" and reap it. Every read is select()-bounded, so a hung or dead
// engine can never wedge the TUI — failures report false and the caller
// pauses the game with a status message.

#include <signal.h>
#include <sys/select.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "chess.h"

namespace plusachess {

// UCI move strings are untrusted engine output: validate against the
// position's legal moves before committing ("e2e4", "e7e8q" -> Move).
// This engine's move model carries ONE promotion move per pawn push (piece
// preset to Queen), so the UCI promo char overwrites the piece here — the
// same mechanism the promotion-picker UI uses. Returns false on malformed
// input or a move that is not legal here.
inline bool matchUciMove(const std::string& uci,
                         const std::vector<Move>& legal, Move& out) {
    if (uci.size() != 4 && uci.size() != 5) return false;
    auto fileOf = [](char c) { return (c >= 'a' && c <= 'h') ? c - 'a' : -1; };
    auto rankOf = [](char c) { return (c >= '1' && c <= '8') ? ('8' - c) : -1; };
    int fc = fileOf(uci[0]), fr = rankOf(uci[1]);
    int tc = fileOf(uci[2]), tr = rankOf(uci[3]);
    if (fc < 0 || fr < 0 || tc < 0 || tr < 0) return false;
    PieceType promo = PieceType::Empty;
    if (uci.size() == 5) {
        switch (uci[4]) {
            case 'q': promo = PieceType::Queen; break;
            case 'r': promo = PieceType::Rook; break;
            case 'b': promo = PieceType::Bishop; break;
            case 'n': promo = PieceType::Knight; break;
            case 'k': promo = PieceType::King; break;  // underpromotion
            default: return false;
        }
    }
    for (const Move& m : legal) {
        if (m.from.col != fc || m.from.row != fr) continue;
        if (m.to.col != tc || m.to.row != tr) continue;
        // from/to pairs are unique among legal moves. A promo char demands
        // a promotion move (and sets the piece); its absence forbids one —
        // a silent Queen guess would hide a truncated engine string.
        if (uci.size() == 5) {
            if (m.promotion == PieceType::Empty) return false;
            out = m;
            out.promotion = promo;
        } else {
            if (m.promotion != PieceType::Empty) return false;
            out = m;
        }
        return true;
    }
    return false;
}

// Platform tag for the bundled engine directory (engines/<tag>/stockfish).
// Mirrors scripts/fetch-engine.sh and install.sh.
inline std::string bundledPlatform() {
    struct utsname u {};
    if (uname(&u) != 0) return "";
    const std::string m = u.machine;
    const char* prefix = std::getenv("PREFIX");
    const bool android = access("/system/bin/sh", X_OK) == 0 ||
        (prefix != nullptr && std::string(prefix).find("/com.termux/") != std::string::npos);
    if (m == "aarch64" || m == "arm64") return android ? "android-aarch64" : "linux-aarch64";
    if (m == "x86_64" || m == "amd64") return "linux-x86_64";
    if (m == "armv7l" || m == "armv8l") return android ? "android-armv7l" : "linux-armv7l";
    return "";
}

// Directory of the running executable: engines/ sits next to a dev-tree
// binary; an installed binary lives in <prefix>/bin with its engine in
// <prefix>/lib/plusachess/.
inline std::string exeDir() {
    char buf[4096];
    const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return "";
    buf[n] = '\0';
    const std::string p(buf);
    const size_t slash = p.rfind('/');
    return slash == std::string::npos ? std::string(".") : p.substr(0, slash);
}

// First <exe> executable on $PATH, or "" — shared by findStockfish and
// llm.h's findCurl.
inline std::string pathLookup(const std::string& exe) {
    const char* path = std::getenv("PATH");
    std::string paths = path ? path : "";
    size_t start = 0;
    while (start <= paths.size()) {
        size_t end = paths.find(':', start);
        if (end == std::string::npos) end = paths.size();
        std::string dir = paths.substr(start, end - start);
        if (dir.empty()) dir = ".";
        std::string cand = dir + "/" + exe;
        if (access(cand.c_str(), X_OK) == 0) return cand;
        if (end == paths.size()) break;
        start = end + 1;
    }
    return "";
}

// Locate the engine binary: (1) $PLUSACHESS_STOCKFISH, (2) the first
// "stockfish" on $PATH, (3) the bundled engines/<platform>/stockfish next to
// the executable, (4) the install-prefix copy. Empty string = nowhere: Pass
// & Play still works and vs mode explains how to get an engine.
inline std::string findStockfish() {
    const char* env = std::getenv("PLUSACHESS_STOCKFISH");
    if (env && *env && access(env, X_OK) == 0) return env;
    std::string cand = pathLookup("stockfish");
    if (!cand.empty()) return cand;
    const std::string dir = exeDir();
    if (!dir.empty()) {
        const std::string plat = bundledPlatform();
        if (!plat.empty()) {
            std::string cand = dir + "/engines/" + plat + "/stockfish";
            if (access(cand.c_str(), X_OK) == 0) return cand;
        }
        std::string cand = dir + "/../lib/plusachess/stockfish";
        if (access(cand.c_str(), X_OK) == 0) return cand;
    }
    return "";
}

// One analysis search's output. UCI scores are SIDE-TO-MOVE RELATIVE (spec:
// "the score from the engine's point of view") — cp favors the side to move
// when positive; mate N means the side to move mates in N, -N means it gets
// mated in N, and mate 0 with an empty bestmove means the side to move is
// checkmated NOW. The caller records whose turn the position had and
// analysis.h normalizes to White.
struct AnalyseResult {
    std::string bestmove;  // empty for a terminal position
    bool haveScore = false;
    bool isMate = false;
    int cp = 0;
    int mate = 0;
    int depth = 0;  // deepest depth whose score we kept
};

// Persistent engine process: fork + two pipes + exec, UCI handshake on
// start, one position+search per think(). RAII: the destructor stops the
// engine, and a killed parent closes the pipes so the engine sees EOF and
// exits on its own — no orphans.
class Stockfish {
public:
    Stockfish() = default;
    ~Stockfish() { stop(); }
    Stockfish(const Stockfish&) = delete;
    Stockfish& operator=(const Stockfish&) = delete;

    bool running() const { return pid_ > 0; }

    // Spawn + handshake. False on any failure (bad path, exec error, no
    // uciok/readyok within the deadline); the engine is reaped either way.
    bool start(const std::string& exe) {
        stop();
        signal(SIGPIPE, SIG_IGN);  // a dead engine's pipe must not kill us
        int toChild[2], fromChild[2];
        if (pipe(toChild) != 0) return false;
        if (pipe(fromChild) != 0) {
            close(toChild[0]);
            close(toChild[1]);
            return false;
        }
        pid_t pid = fork();
        if (pid < 0) {
            close(toChild[0]);
            close(toChild[1]);
            close(fromChild[0]);
            close(fromChild[1]);
            return false;
        }
        if (pid == 0) {
            // Child: wire the pipes, then become the engine. Only
            // async-signal-safe calls run here (the parent is threaded).
            dup2(toChild[0], STDIN_FILENO);
            dup2(fromChild[1], STDOUT_FILENO);
            dup2(fromChild[1], STDERR_FILENO);  // engine noise is not ours to read
            close(toChild[0]);
            close(toChild[1]);
            close(fromChild[0]);
            close(fromChild[1]);
            execl(exe.c_str(), exe.c_str(), static_cast<char*>(nullptr));
            _exit(127);
        }
        toFd_ = toChild[1];
        fromFd_ = fromChild[0];
        close(toChild[0]);
        close(fromChild[1]);
        pid_ = pid;
        // A cold start can be slow (large binary, NNUE init): generous caps.
        if (!send("uci")) return fail();
        if (!readUntil("uciok", 20000)) return fail();
        if (!send("isready")) return fail();
        if (!readUntil("readyok", 20000)) return fail();
        return true;
    }

    // ucinewgame + isready: clears the engine's hash between games.
    // Best-effort — a missed readyok only costs the next search its sync.
    // The isready is required: ucinewgame itself produces no reply, and
    // reading for a readyok that never comes stalls the caller for the full
    // 5 s timeout (it froze the UI on every vs-Stockfish game start).
    void newGame() {
        if (!running()) return;
        if (!send("ucinewgame")) return;
        if (!send("isready")) return;
        readUntil("readyok", 5000);
    }

    // Set one UCI option (e.g. "Skill Level") and flush with isready/readyok
    // so the next search sees it. False on write failure, timeout or a dead
    // engine (fail() reaps it; the caller pauses with a status hint).
    bool setOption(const std::string& name, const std::string& value) {
        if (!running()) return false;
        if (!send("setoption name " + name + " value " + value)) return fail();
        if (!send("isready")) return fail();
        if (!readUntil("readyok", 5000)) return fail();
        return true;
    }

    // position fen <fen> + go movetime <ms> [depth <d>]; on success out holds
    // the best move token ("e2e4" / "e7e8q"). False on "(none)" (no legal
    // moves), timeout, or engine death — the caller then pauses with a status
    // hint. depth > 0 caps the search so weak bots cannot outthink their
    // rating (the engine stops at whichever limit hits first).
    bool think(const std::string& fen, int movetimeMs, std::string& out,
               int depth = 0) {
        if (!running()) return false;
        if (!send("position fen " + fen)) return fail();
        std::string go = "go movetime " + std::to_string(movetimeMs);
        if (depth > 0) go += " depth " + std::to_string(depth);
        if (!send(go)) return fail();
        auto end = std::chrono::steady_clock::now() +
                   std::chrono::milliseconds(movetimeMs + kThinkSlackMs);
        std::string line;
        while (true) {
            long long left = msUntil(end);
            if (left <= 0) return fail();
            if (!readLine(line, left)) return fail();
            if (line.rfind("bestmove", 0) != 0) continue;  // skip info lines
            size_t sp = line.find(' ', 9);
            std::string mv = line.substr(
                9, sp == std::string::npos ? std::string::npos : sp - 9);
            if (mv.empty() || mv == "(none)") return fail();
            out = mv;
            return true;
        }
    }

    // Analysis search: position fen <fen> + go depth D movetime T (the
    // engine stops at whichever limit hits first). Scores come from the
    // deepest info line carrying one; bestmove ends the search — including
    // "(none)", which is a VALID terminal position (mate/stalemate), not a
    // failure. False on timeout or engine death only.
    bool analyse(const std::string& fen, int depth, int movetimeMs,
                 AnalyseResult& out) {
        if (!running()) return false;
        out = AnalyseResult{};
        if (!send("position fen " + fen)) return fail();
        if (!send("go depth " + std::to_string(depth) +
                  " movetime " + std::to_string(movetimeMs)))
            return fail();
        auto end = std::chrono::steady_clock::now() +
                   std::chrono::milliseconds(movetimeMs + kThinkSlackMs);
        std::string line;
        while (true) {
            long long left = msUntil(end);
            if (left <= 0) return fail();
            if (!readLine(line, left)) return fail();
            if (line.rfind("info ", 0) == 0) {
                size_t dp = line.find("depth ");
                const int d = (dp == std::string::npos) ? 0
                                                         : std::atoi(line.c_str() + dp + 6);
                size_t sc = line.find("score ");
                if (sc == std::string::npos) continue;  // nodes/time/pv lines
                if (d < out.depth) continue;             // shallower echo
                if (d > out.depth) {
                    out.depth = d;
                    out.haveScore = false;
                }
                const size_t v = sc + 6;
                if (line.compare(v, 2, "cp") == 0) {
                    out.cp = std::atoi(line.c_str() + v + 3);
                    out.mate = 0;
                    out.isMate = false;
                    out.haveScore = true;
                } else if (line.compare(v, 4, "mate") == 0) {
                    out.mate = std::atoi(line.c_str() + v + 5);
                    out.cp = 0;
                    out.isMate = true;
                    out.haveScore = true;
                }
            } else if (line.rfind("bestmove", 0) == 0) {
                size_t sp = line.find(' ', 9);
                std::string mv = line.substr(
                    9, sp == std::string::npos ? std::string::npos : sp - 9);
                if (mv.empty()) return fail();
                if (mv == "(none)") {
                    // Terminal position (mate/stalemate): a valid result —
                    // the score already parsed above tells the whole tale.
                    out.bestmove.clear();
                    return true;
                }
                out.bestmove = mv;
                return true;
            }
        }
    }

    // quit + close + reap (SIGTERM escalation if the engine ignores quit).
    void stop() {
        if (pid_ > 0) {
            if (toFd_ >= 0) {
                send("quit");
                close(toFd_);  // EOF alone also quits the engine
                toFd_ = -1;
            }
            if (fromFd_ >= 0) {
                close(fromFd_);
                fromFd_ = -1;
            }
            int status = 0;
            if (waitpid(pid_, &status, WNOHANG) == 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                if (waitpid(pid_, &status, WNOHANG) == 0) {
                    kill(pid_, SIGTERM);
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    waitpid(pid_, &status, WNOHANG);
                }
            }
            pid_ = -1;
        } else {
            if (toFd_ >= 0) close(toFd_);
            if (fromFd_ >= 0) close(fromFd_);
            toFd_ = fromFd_ = -1;
        }
    }

private:
    // Search slack beyond movetime before we call the engine wedged.
    static constexpr long long kThinkSlackMs = 15000;

    pid_t pid_ = -1;
    int toFd_ = -1;   // parent -> engine stdin
    int fromFd_ = -1;  // engine stdout -> parent

    bool fail() {
        stop();
        return false;
    }

    static long long msUntil(const std::chrono::steady_clock::time_point& end) {
        auto left = end - std::chrono::steady_clock::now();
        return std::chrono::duration_cast<std::chrono::milliseconds>(left).count();
    }

    bool send(const std::string& cmd) {
        if (toFd_ < 0) return false;
        std::string msg = cmd + "\n";
        size_t off = 0;
        while (off < msg.size()) {
            ssize_t n = write(toFd_, msg.data() + off, msg.size() - off);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return false;  // engine died mid-write
            off += static_cast<size_t>(n);
        }
        return true;
    }

    // One line, bounded by timeoutMs; false on EOF/timeout/error.
    bool readLine(std::string& out, long long timeoutMs) {
        out.clear();
        auto end = std::chrono::steady_clock::now() +
                   std::chrono::milliseconds(timeoutMs);
        char c;
        while (true) {
            long long left = msUntil(end);
            if (left <= 0) return false;
            fd_set fds;
            FD_ZERO(&fds);
            FD_SET(fromFd_, &fds);
            timeval tv{};
            tv.tv_sec = left / 1000;
            tv.tv_usec = (left % 1000) * 1000;
            int r = select(fromFd_ + 1, &fds, nullptr, nullptr, &tv);
            if (r < 0) {
                if (errno == EINTR) continue;
                return false;
            }
            if (r == 0) continue;  // timeout slice elapsed, deadline not yet
            ssize_t n = read(fromFd_, &c, 1);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return false;  // EOF: engine exited
            if (c == '\n') return true;
            if (c != '\r') out += c;
        }
    }

    bool readUntil(const std::string& prefix, long long totalMs) {
        auto end = std::chrono::steady_clock::now() +
                   std::chrono::milliseconds(totalMs);
        std::string line;
        while (true) {
            long long left = msUntil(end);
            if (left <= 0) return false;
            if (!readLine(line, left)) return false;
            if (line.rfind(prefix, 0) == 0) return true;
        }
    }
};

}  // namespace plusachess