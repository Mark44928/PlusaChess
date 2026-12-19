#pragma once
// Kilo Gateway keyless client for PlusaChess "Play with online AI" mode.
//
// The gateway (https://ai-gateway.kilo.ai/api/v1) is OpenAI-compatible and
// serves free models to anonymous callers: GET /models needs no auth, and
// POST /chat/completions works keyless for free models at 200 requests/h
// per IP. Two rules this file lives by:
//   1. NO Authorization header is ever sent — the gateway 401s an
//      unverifiable bearer, so a stray key would break keyless play.
//   2. Free = `:free` suffix OR isFree flag (the gateway's own rule). Zero
//      pricing alone is NOT proof: paid ids can list 0 and still 401.
//
// LLM prose is untrusted input, exactly like engine bestmoves: extractUciMove
// pulls a candidate out of the reply and matchUciMove (uci.h) re-validates it
// against legalMoves() before anything commits.
//
// HTTPS from C++17 stdlib is impossible, so requests run through `curl` as a
// separate process (optional runtime extra, like the Stockfish engine; when
// curl is missing the mode explains itself instead of failing cryptically).
// Every read is deadline-bounded and a dead/hung curl can never wedge the
// TUI: same invariants as the UCI bridge.

#include <signal.h>
#include <sys/select.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>

#include "chess.h"
#include "uci.h"

namespace plusachess {
namespace llm {

inline constexpr const char* kGateway = "https://ai-gateway.kilo.ai/api/v1";

// Completion budget for one move (about 8K). Reasoning models bill their
// thinking tokens against max_tokens: at the old 600 a reasoner hit
// finish_reason "length" with content:null and no tool_call every turn
// (reproduced on Kilo's ~recursive/flint-latest:free). Every Kilo free
// model advertises >= 8192 max_completion_tokens except the openrouter/free
// router, so 8000 gives near-cap room while staying under the smallest 8192.
inline constexpr int kChatMaxTokens = 8000;

// --- minimal JSON (only what the gateway returns) -------------------------

struct Json {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<Json> array;          // Type::Array
    std::vector<std::string> keys;    // Type::Object, parallel to values
    std::vector<Json> values;

    const Json* find(const std::string& key) const {
        for (size_t i = 0; i < keys.size(); ++i)
            if (keys[i] == key) return &values[i];
        return nullptr;
    }
    const Json& at(size_t i) const {
        static const Json kNull;
        return i < array.size() ? array[i] : kNull;
    }
};

inline void appendUtf8(std::string& out, unsigned cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

class JsonParser {
public:
    explicit JsonParser(const std::string& s) : s_(s) {}
    // Malformed input yields Null — remote bytes must never crash the game.
    Json parse() {
        Json v = value();
        return bad_ ? Json() : v;
    }

private:
    const std::string& s_;
    size_t i_ = 0;
    bool bad_ = false;

    void ws() {
        while (i_ < s_.size()) {
            const char c = s_[i_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++i_;
            else break;
        }
    }

    Json value() {
        ws();
        if (i_ >= s_.size()) { bad_ = true; return {}; }
        const char c = s_[i_];
        if (c == '{') return object();
        if (c == '[') return array();
        if (c == '"') {
            Json j;
            j.type = Json::Type::String;
            j.string = stringLit();
            return j;
        }
        if (c == 't' && s_.compare(i_, 4, "true") == 0) {
            i_ += 4;
            Json j;
            j.type = Json::Type::Bool;
            j.boolean = true;
            return j;
        }
        if (c == 'f' && s_.compare(i_, 5, "false") == 0) {
            i_ += 5;
            Json j;
            j.type = Json::Type::Bool;
            return j;
        }
        if (c == 'n' && s_.compare(i_, 4, "null") == 0) {
            i_ += 4;
            return {};
        }
        return number();
    }

    Json object() {
        Json j;
        j.type = Json::Type::Object;
        ++i_;  // '{'
        ws();
        if (i_ < s_.size() && s_[i_] == '}') { ++i_; return j; }
        while (true) {
            ws();
            if (i_ >= s_.size() || s_[i_] != '"') { bad_ = true; return j; }
            std::string key = stringLit();
            if (bad_) return j;
            ws();
            if (i_ >= s_.size() || s_[i_] != ':') { bad_ = true; return j; }
            ++i_;
            j.keys.push_back(std::move(key));
            j.values.push_back(value());
            if (bad_) return j;
            ws();
            if (i_ < s_.size() && s_[i_] == ',') { ++i_; continue; }
            if (i_ < s_.size() && s_[i_] == '}') { ++i_; return j; }
            bad_ = true;
            return j;
        }
    }

    Json array() {
        Json j;
        j.type = Json::Type::Array;
        ++i_;  // '['
        ws();
        if (i_ < s_.size() && s_[i_] == ']') { ++i_; return j; }
        while (true) {
            j.array.push_back(value());
            if (bad_) return j;
            ws();
            if (i_ < s_.size() && s_[i_] == ',') { ++i_; continue; }
            if (i_ < s_.size() && s_[i_] == ']') { ++i_; return j; }
            bad_ = true;
            return j;
        }
    }

    unsigned hex4() {
        if (i_ + 4 > s_.size()) { bad_ = true; return 0; }
        unsigned cp = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = s_[i_++];
            unsigned d;
            if (c >= '0' && c <= '9') d = static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') d = static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') d = static_cast<unsigned>(c - 'A' + 10);
            else { bad_ = true; return 0; }
            cp = cp * 16 + d;
        }
        return cp;
    }

    std::string stringLit() {
        std::string out;
        ++i_;  // opening quote
        while (i_ < s_.size() && s_[i_] != '"') {
            if (s_[i_] == '\\') {
                ++i_;
                if (i_ >= s_.size()) { bad_ = true; return out; }
                const char e = s_[i_++];
                switch (e) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        unsigned cp = hex4();
                        if (bad_) return out;
                        // Surrogate pair: combine, else replacement char.
                        if (cp >= 0xD800 && cp <= 0xDBFF &&
                            i_ + 1 < s_.size() && s_[i_] == '\\' && s_[i_ + 1] == 'u') {
                            const size_t save = i_;
                            i_ += 2;
                            const unsigned lo = hex4();
                            if (!bad_ && lo >= 0xDC00 && lo <= 0xDFFF)
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            else { i_ = save; cp = 0xFFFD; }
                        } else if (cp >= 0xD800 && cp <= 0xDFFF) {
                            cp = 0xFFFD;
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default: bad_ = true; return out;
                }
            } else {
                out += s_[i_++];
            }
        }
        if (i_ >= s_.size()) { bad_ = true; return out; }
        ++i_;  // closing quote
        return out;
    }

    Json number() {
        const size_t start = i_;
        if (i_ < s_.size() && (s_[i_] == '-' || s_[i_] == '+')) ++i_;
        bool digits = false;
        while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') { ++i_; digits = true; }
        if (i_ < s_.size() && s_[i_] == '.') {
            ++i_;
            while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') { ++i_; digits = true; }
        }
        if (digits && i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
            ++i_;
            if (i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) ++i_;
            while (i_ < s_.size() && s_[i_] <= '9' && s_[i_] >= '0') ++i_;
        }
        if (!digits) { bad_ = true; return {}; }
        Json j;
        j.type = Json::Type::Number;
        j.number = std::strtod(s_.substr(start, i_ - start).c_str(), nullptr);
        return j;
    }
};

inline Json parseJson(const std::string& text) {
    JsonParser p(text);
    return p.parse();
}

// Escape a string as a JSON string literal (request-body side). UTF-8 bytes
// pass through; control chars become \uXXXX.
inline std::string jsonString(const std::string& s) {
    std::string out = "\"";
    for (const char* p = s.c_str(); *p; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    out += '"';
    return out;
}

// --- curl runner (one-shot request; the UCI bridge's robustness rules) ----

inline std::string findCurl() {
    const char* env = std::getenv("PLUSACHESS_CURL");
    if (env && *env && access(env, X_OK) == 0) return env;
    return pathLookup("curl");
}

struct CurlRun {
    int code = -1;          // curl exit code (-1 when killed or never started)
    std::string out;        // stdout
    std::string err;        // stderr
    bool started = false;   // false = pipes/fork failed
    bool killed = false;    // had to SIGTERM/SIGKILL
};

inline CurlRun runCurl(const std::string& curlPath,
                       const std::vector<std::string>& args,
                       const std::string& body, int hardDeadlineSec) {
    CurlRun r;
    int inPipe[2], outPipe[2], errPipe[2];
    if (pipe(inPipe) != 0 || pipe(outPipe) != 0 || pipe(errPipe) != 0) return r;
    pid_t pid = fork();
    if (pid < 0) {
        close(inPipe[0]); close(inPipe[1]);
        close(outPipe[0]); close(outPipe[1]);
        close(errPipe[0]); close(errPipe[1]);
        return r;
    }
    if (pid == 0) {
        dup2(inPipe[0], STDIN_FILENO);
        dup2(outPipe[1], STDOUT_FILENO);
        dup2(errPipe[1], STDERR_FILENO);
        close(inPipe[0]); close(inPipe[1]);
        close(outPipe[0]); close(outPipe[1]);
        close(errPipe[0]); close(errPipe[1]);
        std::vector<char*> argv;
        argv.push_back(const_cast<char*>(curlPath.c_str()));
        for (const std::string& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        execv(curlPath.c_str(), argv.data());
        _exit(127);
    }
    r.started = true;
    close(inPipe[0]);
    close(outPipe[1]);
    close(errPipe[1]);
    signal(SIGPIPE, SIG_IGN);  // a curl that dies mid-request must not kill us
    // Body (always small: a FEN plus a move list) via stdin, then EOF.
    if (!body.empty()) {
        size_t off = 0;
        while (off < body.size()) {
            const ssize_t n = write(inPipe[1], body.data() + off, body.size() - off);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;  // curl went away; its exit code tells the story
            off += static_cast<size_t>(n);
        }
    }
    close(inPipe[1]);
    // Drain stdout+stderr until EOF, capped, with a hard deadline.
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(hardDeadlineSec);
    bool outOpen = true, errOpen = true;
    constexpr size_t kOutCap = 8u * 1024u * 1024u, kErrCap = 64u * 1024u;
    char buf[8192];
    while (outOpen || errOpen) {
        const long long left = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) break;
        fd_set fds;
        FD_ZERO(&fds);
        if (outOpen) FD_SET(outPipe[0], &fds);
        if (errOpen) FD_SET(errPipe[0], &fds);
        const int maxFd = (outOpen && outPipe[0] > errPipe[0]) ? outPipe[0] : errPipe[0];
        timeval tv{};
        tv.tv_sec = left / 1000;
        tv.tv_usec = (left % 1000) * 1000;
        const int n = select(maxFd + 1, &fds, nullptr, nullptr, &tv);
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (n == 0) continue;
        if (outOpen && FD_ISSET(outPipe[0], &fds)) {
            const ssize_t k = read(outPipe[0], buf, sizeof(buf));
            if (k > 0) {
                size_t take = static_cast<size_t>(k);
                if (r.out.size() + take > kOutCap) take = kOutCap > r.out.size() ? kOutCap - r.out.size() : 0;
                r.out.append(buf, take);
            } else if (k == 0 || (k < 0 && errno != EINTR)) {
                outOpen = false;
            }
        }
        if (errOpen && FD_ISSET(errPipe[0], &fds)) {
            const ssize_t k = read(errPipe[0], buf, sizeof(buf));
            if (k > 0) {
                size_t take = static_cast<size_t>(k);
                if (r.err.size() + take > kErrCap) take = kErrCap > r.err.size() ? kErrCap - r.err.size() : 0;
                r.err.append(buf, take);
            } else if (k == 0 || (k < 0 && errno != EINTR)) {
                errOpen = false;
            }
        }
    }
    close(outPipe[0]);
    close(errPipe[0]);
    // Reap, escalating if curl ignores everything.
    int status = 0;
    if (waitpid(pid, &status, WNOHANG) == 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        if (waitpid(pid, &status, WNOHANG) == 0) {
            kill(pid, SIGTERM);
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            if (waitpid(pid, &status, WNOHANG) == 0) {
                kill(pid, SIGKILL);
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                waitpid(pid, &status, WNOHANG);
                r.killed = true;
            }
        }
    }
    if (WIFEXITED(status)) r.code = WEXITSTATUS(status);
    return r;
}

// DNS/connect hiccups are common on phones and die in seconds — one retry.
// Gateway-level errors (error JSON bodies) and timeouts are not retried.
inline CurlRun runCurlRetried(const std::string& curlPath,
                              const std::vector<std::string>& args,
                              const std::string& body, int hardDeadlineSec) {
    CurlRun r = runCurl(curlPath, args, body, hardDeadlineSec);
    if (r.code == 6 || r.code == 7) {
        std::this_thread::sleep_for(std::chrono::milliseconds(750));
        r = runCurl(curlPath, args, body, hardDeadlineSec);
    }
    return r;
}

// Map curl's exit code into something a status line can show. HTTP-level
// failures are NOT mapped here: curl runs without -f, so the gateway's error
// body arrives on stdout and gatewayErrorMessage() renders it.
inline std::string describeCurlError(const CurlRun& r) {
    if (!r.started) return "could not start curl";
    if (r.killed) return "timed out";
    switch (r.code) {
        case 6: return "no DNS (offline?)";
        case 7: return "could not connect (offline?)";
        case 28: return "timed out";
        default: break;
    }
    if (r.code != 0) return "curl exit " + std::to_string(r.code);
    return "bad gateway response";
}

// The gateway's error envelope: {"error":{"message":"...","code":400}}
// (code is numeric or a string like PAID_MODEL_AUTH_REQUIRED). "" when the
// body carries no error — runs without curl -f so this is the real message.
inline std::string gatewayErrorMessage(const Json& j) {
    const Json* e = j.find("error");
    if (!e || e->type != Json::Type::Object) return "";
    std::string msg;
    const Json* m = e->find("message");
    if (m && m->type == Json::Type::String && !m->string.empty()) msg = m->string;
    const Json* c = e->find("code");
    std::string code;
    if (c && c->type == Json::Type::Number)
        code = std::to_string(static_cast<int>(c->number));
    else if (c && c->type == Json::Type::String)
        code = c->string;
    if (!code.empty()) msg = msg.empty() ? "HTTP " + code : msg + " [HTTP " + code + "]";
    return msg.empty() ? "gateway error" : msg;
}

// --- model catalog ----------------------------------------------------------

struct Model {
    std::string id;
    std::string name;
};

inline bool isFreeModel(const Json& m) {
    const Json* id = m.find("id");
    if (id && id->type == Json::Type::String) {
        const std::string& s = id->string;
        if (s.size() >= 5 && s.compare(s.size() - 5, 5, ":free") == 0) return true;
    }
    const Json* f = m.find("isFree");
    return f && f->type == Json::Type::Bool && f->boolean;
}

// Pure: catalog JSON -> the free rows, gateway order preserved.
inline std::vector<Model> parseFreeModels(const Json& catalog) {
    std::vector<Model> out;
    const Json* data = catalog.find("data");
    if (!data || data->type != Json::Type::Array) return out;
    for (const Json& m : data->array) {
        if (!isFreeModel(m)) continue;
        const Json* id = m.find("id");
        if (!id || id->type != Json::Type::String || id->string.empty()) continue;
        Model mod;
        mod.id = id->string;
        const Json* name = m.find("name");
        if (name && name->type == Json::Type::String) mod.name = name->string;
        out.push_back(std::move(mod));
    }
    return out;
}

// --- offline catalog cache & exports ---------------------------------------
// The last successful free-model list lives here so a DNS/connect hiccup
// never locks the picker out, and exported PGN/FEN text lands here too.
// Best-effort both ways: a cache that cannot be written or read is ignored,
// never fatal. Stale by design — availability churns, and a wrong id
// surfaces the gateway's own error message at chat time.

inline std::string cacheDir() {
    const char* xdg = std::getenv("XDG_CACHE_HOME");
    std::string base;
    if (xdg && *xdg) {
        base = xdg;
    } else if (const char* home = std::getenv("HOME")) {
        if (*home) base = std::string(home) + "/.cache";
    }
    if (base.empty()) return "";
    return base + "/plusachess";
}

// mkdir -p the cache dir; false when no usable base exists. A fresh system
// may lack even ~/.cache, so every missing level is created; EEXIST is the
// common, ignored case.
inline bool makeCacheDirs() {
    const std::string dir = cacheDir();
    if (dir.empty()) return false;
    std::string acc;
    for (const char c : dir) {
        acc += c;
        if (c == '/') ::mkdir(acc.c_str(), 0755);
    }
    ::mkdir(dir.c_str(), 0755);
    return true;
}

inline std::string cachePath() {
    const std::string dir = cacheDir();
    return dir.empty() ? "" : dir + "/free-models.txt";
}

inline bool saveCachedModels(const std::vector<Model>& models) {
    const std::string path = cachePath();
    if (path.empty() || !makeCacheDirs()) return false;
    std::ofstream f(path, std::ios::trunc);
    if (!f) return false;
    for (const Model& m : models) f << m.id << "\n";
    return static_cast<bool>(f);
}

// Short display form for status lines: $HOME -> ~ so 80-column frames fit
// (a full /data/data/com.termux/files/home/.cache/... path clips the hint).
inline std::string shortPath(const std::string& path) {
    const char* home = std::getenv("HOME");
    if (home && *home) {
        const std::string h(home);
        if (path.compare(0, h.size(), h) == 0 &&
            (path.size() == h.size() || path[h.size()] == '/'))
            return "~" + path.substr(h.size());
    }
    return path;
}

// Save `text` into <cache>/<filename>. False (with errOut) when the cache
// dir or file cannot be written. The write is instant; the clipboard is not.
inline bool saveExport(const std::string& filename, const std::string& text,
                       std::string& pathOut, std::string& errOut) {
    if (!makeCacheDirs()) {
        errOut = "cannot locate a cache dir";
        return false;
    }
    pathOut = cacheDir() + "/" + filename;
    std::ofstream f(pathOut, std::ios::trunc);
    if (!f) {
        errOut = "cannot write " + shortPath(pathOut);
        return false;
    }
    f << text;
    if (!f) {
        errOut = "cannot write " + shortPath(pathOut);
        return false;
    }
    return true;
}

// Blocking: hand the saved file to termux-api's clipboard tool. Call it off
// the UI thread — termux-clipboard-set wakes the Termux:API app and takes
// seconds on Android (measured 3-9 s here), which used to freeze the TUI.
// Bounded by `timeout` so a wedged Termux:API can't keep a worker alive.
inline bool copyToClipboard(const std::string& path) {
    return std::system(("timeout 15 termux-clipboard-set < '" + path + "' 2>/dev/null").c_str()) == 0;
}

// Synchronous convenience wrapper: write + clipboard, one-line status.
inline std::string exportText(const std::string& filename, const std::string& text) {
    std::string path, err;
    if (!saveExport(filename, text, path, err)) return err;
    if (copyToClipboard(path)) return "copied to clipboard";
    return "saved: " + path;
}

inline std::vector<Model> loadCachedModels() {
    std::vector<Model> out;
    const std::string path = cachePath();
    if (path.empty()) return out;
    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) out.push_back(Model{line, ""});
    }
    return out;
}

inline bool fetchFreeModels(std::vector<Model>& out, std::string& err) {
    const std::string curl = findCurl();
    if (curl.empty()) {
        err = "curl not found";
        return false;
    }
    const CurlRun r = runCurlRetried(curl,
        {"-sS", "--max-time", "20",
         "-H", "User-Agent: PlusaChess",
         std::string(kGateway) + "/models"},
        "", 30);
    if (r.code != 0) {
        err = describeCurlError(r);
        return false;
    }
    const Json catalog = parseJson(r.out);
    const std::string gerr = gatewayErrorMessage(catalog);
    if (!gerr.empty()) {
        err = gerr;
        return false;
    }
    out = parseFreeModels(catalog);
    return true;
}

// --- chat completion --------------------------------------------------------

// --- structured move contract (MCP-shaped) ---------------------------------

// The single tool the model may call. Sent with tool_choice "auto" — never
// hard-forced — because some free-pool models reject forced choices; the
// reply parser prefers tool_calls, then JSON content, then raw text, and
// extractUciMove/matchUciMove validate whatever comes out.
inline const std::string kMakeMoveTool =
    R"({"type":"function","function":{"name":"make_move","description":"Play one chess move. The move must be one of the legal moves listed in the user message.","parameters":{"type":"object","properties":{"move":{"type":"string","description":"UCI coordinate move copied exactly from the legal list, e.g. \"e7e5\", or a promotion like \"e7e8q\""}},"required":["move"]}}})";

// Path 1: a make_move tool call. Per spec, function.arguments is a JSON
// *string* ({"move":"e2e4"}); a few providers deviate and send an object.
inline std::string toolCallMove(const Json& response) {
    const Json* choices = response.find("choices");
    if (!choices || choices->type != Json::Type::Array || choices->array.empty())
        return "";
    const Json* msg = choices->at(0).find("message");
    if (!msg) return "";
    const Json* calls = msg->find("tool_calls");
    if (!calls || calls->type != Json::Type::Array || calls->array.empty())
        return "";
    const Json* fn = calls->at(0).find("function");
    if (!fn) return "";
    const Json* nm = fn->find("name");
    if (nm && nm->type == Json::Type::String && nm->string != "make_move")
        return "";  // a hallucinated tool name is not the contract
    const Json* args = fn->find("arguments");
    if (!args) return "";
    const Json* parsedRoot = nullptr;
    Json parsedArgs;
    if (args->type == Json::Type::String) {
        parsedArgs = parseJson(args->string);
        parsedRoot = &parsedArgs;
    } else if (args->type == Json::Type::Object) {
        parsedRoot = args;
    }
    if (!parsedRoot) return "";
    const Json* mv = parsedRoot->find("move");
    if (mv && mv->type == Json::Type::String) return mv->string;
    return "";
}

// Path 2: the content itself is a JSON object {"move": ...} — direct, or
// inside a markdown fence / stray prose (first '{' .. last '}').
inline std::string jsonContentMove(const std::string& content) {
    auto fromJsonText = [](const std::string& text) -> std::string {
        const Json j = parseJson(text);
        const Json* mv = j.find("move");
        return (mv && mv->type == Json::Type::String) ? mv->string : std::string();
    };
    const std::string direct = fromJsonText(content);
    if (!direct.empty()) return direct;
    const size_t lb = content.find('{'), rb = content.rfind('}');
    if (lb != std::string::npos && rb != std::string::npos && rb > lb)
        return fromJsonText(content.substr(lb, rb - lb + 1));
    return "";
}

// Pure reply reducer: parsed chat-completion JSON -> move candidate (or a
// status-line error). Prefers a make_move tool call, then {"move": ...} JSON
// in the content, then raw content text. Reasoning models put their scratch
// work in a separate `reasoning` field; only tool_calls/content may carry the
// answer. When thinking ate the whole token budget they end with
// finish_reason "length", content:null and no tool call — that is a token
// budget problem, not a refusal, and gets its own hint.
inline bool moveCandidateFromReply(const Json& j, std::string& outCandidate,
                                   std::string& err) {
    const std::string gerr = gatewayErrorMessage(j);
    if (!gerr.empty()) {
        err = gerr;
        return false;
    }
    const Json* choices = j.find("choices");
    if (!choices || choices->type != Json::Type::Array || choices->array.empty()) {
        err = "malformed gateway reply";
        return false;
    }
    std::string candidate = toolCallMove(j);
    if (candidate.empty()) {
        const Json* msg = choices->at(0).find("message");
        const Json* content = msg ? msg->find("content") : nullptr;
        if (content && content->type == Json::Type::String && !content->string.empty()) {
            candidate = jsonContentMove(content->string);
            if (candidate.empty()) candidate = content->string;  // raw text path
        }
    }
    if (candidate.empty()) {
        const Json* fr = choices->at(0).find("finish_reason");
        const bool truncated =
            fr && fr->type == Json::Type::String && fr->string == "length";
        err = truncated
                  ? "reply hit the token limit while reasoning - try a non-reasoning model"
                  : "empty reply (reasoning-only or refused)";
        return false;
    }
    outCandidate = std::move(candidate);
    return true;
}

// One keyless completion. No Authorization header, ever (see file header).
// The reply is reduced to a move candidate by moveCandidateFromReply.
// Everything downstream still validates the candidate against legalMoves()
// before it may touch the board.
inline bool chatCompletion(const std::string& curlPath, const std::string& model,
                           const std::string& system, const std::string& user,
                           std::string& outCandidate, std::string& err) {
    const std::string body =
        std::string("{\"model\":") + jsonString(model) +
        ",\"messages\":[{\"role\":\"system\",\"content\":" + jsonString(system) +
        "},{\"role\":\"user\",\"content\":" + jsonString(user) + "}],"
        "\"tools\":[" + kMakeMoveTool + "],\"tool_choice\":\"auto\","
        "\"max_tokens\":" + std::to_string(kChatMaxTokens) +
        ",\"stream\":false}";
    // 90 s: thinking models can take tens of seconds before the move
    // (observed ~20-52 s on free reasoners); the worker keeps the UI live.
    const CurlRun r = runCurlRetried(curlPath,
        {"-sS", "--max-time", "90", "-X", "POST",
         "-H", "Content-Type: application/json",
         "-H", "User-Agent: PlusaChess",
         "--data-binary", "@-",
         std::string(kGateway) + "/chat/completions"},
        body, 100);
    if (r.code != 0) {
        err = describeCurlError(r);
        return false;
    }
    return moveCandidateFromReply(parseJson(r.out), outCandidate, err);
}

// --- move extraction (untrusted prose -> legal move) ------------------------

// The prompt's legal-move list, in the exact UCI shape matchUciMove parses.
inline std::string legalListUci(const std::vector<Move>& legal) {
    std::string out;
    for (const Move& m : legal) {
        if (!out.empty()) out += ", ";
        out += static_cast<char>('a' + m.from.col);
        out += std::to_string(8 - m.from.row);
        out += static_cast<char>('a' + m.to.col);
        out += std::to_string(8 - m.to.row);
        switch (m.promotion) {
            case PieceType::Queen: out += 'q'; break;
            case PieceType::Rook: out += 'r'; break;
            case PieceType::Bishop: out += 'b'; break;
            case PieceType::Knight: out += 'n'; break;
            case PieceType::King: out += 'k'; break;
            default: break;
        }
    }
    return out;
}

// Pull the first UCI-looking token out of model prose and validate it against
// the legal moves ("e2e4" bare, inside sentences, markdown, dashed, upper-
// case). Returns false when nothing legal is present; the caller retries or
// pauses. matchUciMove is the trust boundary — prose never reaches the board.
inline bool extractUciMove(const std::string& text, const std::vector<Move>& legal,
                           Move& out) {
    auto inClass = [](char c) {
        return (c >= 'a' && c <= 'h') || (c >= 'A' && c <= 'H') ||
               (c >= '1' && c <= '8') ||
               c == 'q' || c == 'r' || c == 'b' || c == 'n' || c == 'k' ||
               c == 'Q' || c == 'R' || c == 'B' || c == 'N' || c == 'K' ||
               c == '-';
    };
    std::string tok;
    auto flush = [&]() -> bool {
        if (tok.empty()) return false;
        std::string norm;
        for (const char c : tok) {
            if (c == '-') continue;
            norm += static_cast<char>(
                std::tolower(static_cast<unsigned char>(c)));
        }
        tok.clear();
        if (norm.size() != 4 && norm.size() != 5) return false;
        return matchUciMove(norm, legal, out);
    };
    for (const char c : text) {
        if (inClass(c)) {
            tok += c;
        } else if (flush()) {
            return true;
        }
    }
    return flush();
}

}  // namespace llm
}  // namespace plusachess