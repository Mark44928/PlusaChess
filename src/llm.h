#pragma once
// Small file/export helpers for PlusaChess overlays (PGN/FEN copy & save).
// The Kilo Gateway online-AI client is gone; these helpers stay because the
// PGN/FEN overlays still export files and hand them to the clipboard.
//
// HTTPS/stdlib limits made the old client run through `curl`; these helpers
// need no network at all.

#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/stat.h>

namespace plusachess {
namespace llm {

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

// Replace $HOME with ~ for display (a full /data/... path clips the hint).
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

// Write the export file under the cache dir; false when the cache dir or file
// cannot be written. The write is instant; the clipboard is not.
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
inline std::string shellSingleQuote(const std::string& value) {
    std::string out = "'";
    for (const char c : value) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    out += "'";
    return out;
}

inline bool copyToClipboard(const std::string& path) {
    return std::system(("timeout 15 termux-clipboard-set < " + shellSingleQuote(path) + " 2>/dev/null").c_str()) == 0;
}

// Synchronous convenience wrapper: write + clipboard, one-line status.
inline std::string exportText(const std::string& filename, const std::string& text) {
    std::string path, err;
    if (!saveExport(filename, text, path, err)) return err;
    if (copyToClipboard(path)) return "copied to clipboard";
    return "saved: " + path;
}

}  // namespace llm
}  // namespace plusachess
