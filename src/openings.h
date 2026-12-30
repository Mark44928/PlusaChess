#pragma once
// Opening recognition by SAN move prefix (header-only, shared by the TUI).
// Kept in sync with the OPENINGS table in data.js; longest prefix wins.
#include <string>
#include <vector>

namespace plusachess {

struct OpeningEntry {
    const char* moves;
    const char* name;
};

inline const std::vector<OpeningEntry>& openingBook() {
    static const std::vector<OpeningEntry> kBook = {
        // First moves / irregular openings
        {"e4", "King's Pawn Opening"},
        {"d4", "Queen's Pawn Opening"},
        {"c4", "English Opening"},
        {"Nf3", "Réti Opening"},
        {"g3", "King's Indian Attack"},
        {"b3", "Nimzo-Larsen Attack"},
        {"b4", "Orangutan Opening"},
        {"f4", "Bird's Opening"},
        {"Nc3", "Dunst Opening"},
        {"e3", "Van't Kruijs Opening"},
        {"c3", "Saragossa Opening"},
        {"d3", "Mieses Opening"},
        {"g4", "Grob's Attack"},
        {"a3", "Anderssen's Opening"},
        {"h3", "Clemenz Opening"},
        // English / Réti
        {"c4 e5", "English Opening: Reversed Sicilian"},
        {"c4 c5", "English Opening: Symmetrical"},
        {"c4 Nf6", "English Opening: Anglo-Indian Defense"},
        {"c4 e6", "English Opening: Agincourt Defense"},
        {"c4 e5 Nc3", "English Opening: Reversed Sicilian"},
        {"c4 Nf6 Nc3", "English Opening: Anglo-Indian Defense"},
        {"Nf3 d5 c4", "Réti Opening"},
        {"Nf3 d5 c4 e6", "Réti Opening"},
        {"Nf3 d5 g3", "King's Indian Attack"},
        {"Nf3 Nf6 c4", "Réti Opening"},
        {"g3 d5 Nf3", "King's Indian Attack"},
        // 1.e4 e5
        {"e4 e5", "Open Game"},
        {"e4 e5 Nf3", "King's Knight Opening"},
        {"e4 e5 Nf3 Nc6", "King's Knight Opening"},
        {"e4 e5 Nf3 Nf6", "Petrov's Defense"},
        {"e4 e5 Nf3 Nf6 Nxe5", "Petrov's Defense"},
        {"e4 e5 Nf3 d6", "Philidor Defense"},
        {"e4 e5 Nf3 Nc6 d4", "Scotch Game"},
        {"e4 e5 Nf3 Nc6 d4 exd4", "Scotch Game"},
        {"e4 e5 Nf3 Nc6 d4 exd4 Nxd4", "Scotch Game"},
        {"e4 e5 Nf3 Nc6 d4 exd4 c3", "Danish Gambit"},
        {"e4 e5 Nf3 Nc6 Bb5", "Ruy Lopez"},
        {"e4 e5 Nf3 Nc6 Bb5 a6", "Ruy Lopez: Morphy Defense"},
        {"e4 e5 Nf3 Nc6 Bb5 a6 Bxc6", "Ruy Lopez: Exchange Variation"},
        {"e4 e5 Nf3 Nc6 Bb5 a6 Ba4 Nf6 O-O Be7", "Ruy Lopez: Closed"},
        {"e4 e5 Nf3 Nc6 Bb5 a6 Ba4 Nf6 O-O Nxe4", "Ruy Lopez: Open Variation"},
        {"e4 e5 Nf3 Nc6 Bb5 Nf6", "Ruy Lopez: Berlin Defense"},
        {"e4 e5 Nf3 Nc6 Bb5 Nf6 O-O Nxe4", "Ruy Lopez: Berlin Defense, Open Variation"},
        {"e4 e5 Nf3 Nc6 Bb5 Bc5", "Ruy Lopez: Cordel Defense"},
        {"e4 e5 Nf3 Nc6 Bb5 d6", "Ruy Lopez: Steinitz Defense"},
        {"e4 e5 Nf3 Nc6 Bb5 f5", "Ruy Lopez: Schliemann Defense"},
        {"e4 e5 Nf3 Nc6 Bb5 Nd4", "Ruy Lopez: Bird's Defense"},
        {"e4 e5 Nf3 Nc6 Bb5 Nge7", "Ruy Lopez: Cozio Defense"},
        {"e4 e5 Nf3 Nc6 Bc4", "Italian Game"},
        {"e4 e5 Nf3 Nc6 Bc4 Bc5", "Italian Game: Giuoco Piano"},
        {"e4 e5 Nf3 Nc6 Bc4 Bc5 b4", "Evans Gambit"},
        {"e4 e5 Nf3 Nc6 Bc4 Bc5 c3", "Italian Game: Giuoco Piano"},
        {"e4 e5 Nf3 Nc6 Bc4 Nf6", "Italian Game: Two Knights Defense"},
        {"e4 e5 Nf3 Nc6 Bc4 Nf6 Ng5", "Two Knights Defense: Fried Liver Attack"},
        {"e4 e5 Nc3", "Vienna Game"},
        {"e4 e5 Nc3 Nf6 f4", "Vienna Gambit"},
        {"e4 e5 Bc4", "Bishop's Opening"},
        {"e4 e5 Bc4 Nf6", "Bishop's Opening"},
        {"e4 e5 f4", "King's Gambit"},
        {"e4 e5 f4 exf4", "King's Gambit Accepted"},
        {"e4 e5 d4", "Center Game"},
        // Sicilian
        {"e4 c5", "Sicilian Defense"},
        {"e4 c5 Nf3", "Sicilian Defense: Open"},
        {"e4 c5 Nf3 d6", "Sicilian Defense: Open"},
        {"e4 c5 Nf3 Nc6", "Sicilian Defense: Old Sicilian"},
        {"e4 c5 Nf3 e6", "Sicilian Defense: French Variation"},
        {"e4 c5 Nc3", "Sicilian Defense: Closed"},
        {"e4 c5 c3", "Sicilian Defense: Alapin Variation"},
        {"e4 c5 d4", "Sicilian Defense: Smith-Morra Gambit"},
        {"e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 a6", "Sicilian Defense: Najdorf Variation"},
        {"e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 g6", "Sicilian Defense: Dragon Variation"},
        {"e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 e6", "Sicilian Defense: Scheveningen Variation"},
        {"e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 e5", "Sicilian Defense: Sveshnikov Variation"},
        {"e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 Nc6", "Sicilian Defense: Classical Variation"},
        {"e4 c5 Nf3 Nc6 d4 cxd4 Nxd4", "Sicilian Defense: Open"},
        // French
        {"e4 e6", "French Defense"},
        {"e4 e6 d4 d5", "French Defense"},
        {"e4 e6 d4 d5 Nc3", "French Defense: Classical Variation"},
        {"e4 e6 d4 d5 Nc3 Bb4", "French Defense: Winawer Variation"},
        {"e4 e6 d4 d5 Nc3 Nf6", "French Defense: Classical Variation"},
        {"e4 e6 d4 d5 Nd2", "French Defense: Tarrasch Variation"},
        {"e4 e6 d4 d5 e5", "French Defense: Advance Variation"},
        {"e4 e6 d4 d5 exd5", "French Defense: Exchange Variation"},
        // Caro-Kann
        {"e4 c6", "Caro-Kann Defense"},
        {"e4 c6 d4 d5", "Caro-Kann Defense"},
        {"e4 c6 d4 d5 Nc3", "Caro-Kann Defense: Main Line"},
        {"e4 c6 d4 d5 Nc3 dxe4 Nxe4", "Caro-Kann Defense: Main Line"},
        {"e4 c6 d4 d5 Nc3 dxe4 Nxe4 Bf5", "Caro-Kann Defense: Classical Variation"},
        {"e4 c6 d4 d5 Nf3", "Caro-Kann Defense: Two Knights Variation"},
        {"e4 c6 d4 d5 e5", "Caro-Kann Defense: Advance Variation"},
        {"e4 c6 d4 d5 exd5 cxd5", "Caro-Kann Defense: Exchange Variation"},
        // Other 1.e4 defenses
        {"e4 d5", "Scandinavian Defense"},
        {"e4 d5 exd5 Qxd5", "Scandinavian Defense"},
        {"e4 Nf6", "Alekhine's Defense"},
        {"e4 Nc6", "Nimzowitsch Defense"},
        {"e4 d6", "Pirc Defense"},
        {"e4 d6 d4 Nf6 Nc3 g6", "Pirc Defense: Main Line"},
        {"e4 g6", "Modern Defense"},
        {"e4 g6 d4 Bg7 Nc3 d6", "Modern Defense"},
        // 1.d4 d5
        {"d4 d5", "Closed Game"},
        {"d4 d5 c4", "Queen's Gambit"},
        {"d4 d5 c4 e6", "Queen's Gambit Declined"},
        {"d4 d5 c4 e6 Nc3 Nf6", "Queen's Gambit Declined"},
        {"d4 d5 c4 e6 Nc3 Nf6 Bg5", "Queen's Gambit Declined: Orthodox Defense"},
        {"d4 d5 c4 e6 Nc3 c5", "Tarrasch Defense"},
        {"d4 d5 c4 e6 Nc3 c6", "Semi-Slav Defense"},
        {"d4 d5 c4 c6", "Slav Defense"},
        {"d4 d5 c4 c6 Nf3 Nf6", "Slav Defense"},
        {"d4 d5 c4 c6 Nf3 Nf6 Nc3 dxc4", "Slav Defense: Modern Line"},
        {"d4 d5 c4 c6 Nf3 Nf6 Nc3 e6", "Semi-Slav Defense"},
        {"d4 d5 c4 dxc4", "Queen's Gambit Accepted"},
        {"d4 d5 Nf3", "Queen's Pawn Game"},
        {"d4 d5 Bf4", "London System"},
        // Indian / others after 1.d4 Nf6
        {"d4 Nf6", "Indian Defense"},
        {"d4 Nf6 c4 e6", "Indian Defense: East Indian Defense"},
        {"d4 Nf6 c4 e6 Nc3 Bb4", "Nimzo-Indian Defense"},
        {"d4 Nf6 c4 e6 Nc3 Bb4 e3", "Nimzo-Indian Defense: Rubinstein System"},
        {"d4 Nf6 c4 e6 Nc3 Bb4 Qc2", "Nimzo-Indian Defense: Classical Variation"},
        {"d4 Nf6 c4 e6 Nf3 b6", "Queen's Indian Defense"},
        {"d4 Nf6 c4 e6 Nf3 b6 g3", "Queen's Indian Defense: Fianchetto Variation"},
        {"d4 Nf6 c4 g6", "King's Indian Defense"},
        {"d4 Nf6 c4 g6 Nc3 Bg7 e4 d6", "King's Indian Defense"},
        {"d4 Nf6 c4 g6 Nc3 Bg7 e4 d6 Nf3", "King's Indian Defense: Classical Variation"},
        {"d4 Nf6 c4 g6 Nc3 Bg7 e4 d6 f3", "King's Indian Defense: Sämisch Variation"},
        {"d4 Nf6 c4 g6 Nc3 d5", "Grünfeld Defense"},
        {"d4 Nf6 c4 c5", "Benoni Defense"},
        {"d4 Nf6 c4 e6 Nc3 c5", "Benoni Defense"},
        {"d4 Nf6 Bf4", "London System"},
        {"d4 Nf6 Nf3 e6 Bf4", "London System"},
        {"d4 f5", "Dutch Defense"},
        {"d4 e6", "Queen's Pawn: French Defense"},
    };
    return kBook;
}

inline std::string normOpeningSan(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s)
        if (c != '+' && c != '#' && c != '!' && c != '?') out.push_back(c);
    return out;
}

// Returns the longest matching opening name for the SAN move list, or "".
inline std::string openingName(const std::vector<std::string>& sans) {
    if (sans.empty()) return {};
    std::vector<std::string> played;
    played.reserve(sans.size());
    for (auto& s : sans) played.push_back(normOpeningSan(s));
    const char* best = nullptr;
    size_t bestLen = 0;
    for (auto& e : openingBook()) {
        std::vector<std::string> toks;
        std::string tok;
        const char* p = e.moves;
        for (; *p; ++p) {
            if (*p == ' ') {
                if (!tok.empty()) { toks.push_back(tok); tok.clear(); }
            } else {
                tok.push_back(*p);
            }
        }
        if (!tok.empty()) toks.push_back(tok);
        if (toks.size() > played.size() || toks.size() < bestLen) continue;
        bool match = true;
        for (size_t i = 0; i < toks.size(); ++i)
            if (toks[i] != played[i]) { match = false; break; }
        if (match && toks.size() >= bestLen) {
            bestLen = toks.size();
            best = e.name;
        }
    }
    return best ? std::string(best) : std::string();
}

inline const char* openingNameOrEmpty(const std::vector<std::string>& sans) {
    static thread_local std::string cache;
    cache = openingName(sans);
    return cache.c_str();
}

}  // namespace plusachess
