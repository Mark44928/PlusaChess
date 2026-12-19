// Named opponents for "play a bot" (menu [2]) and Blindfold ([4]).
//
// The roster replaces the old Easy/Normal/Hard difficulty levels: every bot
// is a Stockfish configuration (UCI options + search limits), except Fib,
// which plays pure random legal moves and needs no engine at all. Elo
// numbers are approximate targets on Stockfish's own scale (UCI_Elo is
// calibrated 1320-3190; below that the bots lean on Skill Level, shallow
// depth, short move time and deliberate blunders) — human ratings differ,
// treat the ladder as steps, not ratings.
#pragma once
#include <cstdio>

struct Bot {
    const char* name;
    int elo;           // display target; 0 = random, Nox = max strength
    bool random;       // pure random legal moves, no engine needed
    int depth;         // 0 = no depth cap (movetime only)
    int moveTimeMs;
    int skill;         // Stockfish Skill Level when !eloLimit
    bool eloLimit;     // UCI_LimitStrength true + UCI_Elo elo (overrides skill)
    int threads;
    int hashMb;
    int blunderPct;    // chance per move to play a random legal move instead
    const char* desc;  // one-line personality shown in Settings
    // Bot chat (Chess.com-style): the bot talks at key moments — game start,
    // reactions to your moves, comments on its own, and the end lines. Weak
    // bots are chatty; Nox barely talks. chatPct is the per-move chance.
    const char* intro;
    const char* const* reactions;
    int reactionN;
    const char* const* ownChats;
    int ownN;
    const char* winLine;
    const char* loseLine;
    const char* drawLine;
    int chatPct;
};

inline constexpr int kBotCount = 8;
inline constexpr int kDefaultBot = 7;  // Nox: keep full-strength default

inline const Bot& botAt(int i) {
    static const char* kFibReactions[] = {"uh", "fib fib fib?", "oops"};
    static const char* kFibOwn[] = {"fib!", "..."};
    static const char* kJakeReactions[] = {"nice!", "cool!", "wow"};
    static const char* kJakeOwn[] = {"jake did it!", "ok"};
    static const char* kKramReactions[] = {"good", "hmm", "interesting"};
    static const char* kKramOwn[] = {"kram thinks", "yes"};
    static const char* kGuxReactions[] = {"nice move", "ok", "hmm"};
    static const char* kGuxOwn[] = {"gux likes this", "sure"};
    static const char* kRokidReactions[] = {"solid", "sharp", "hmm"};
    static const char* kRokidOwn[] = {"rokid says fine", "ok"};
    static const char* kMastasReactions[] = {"strong move", "careful now", "interesting"};
    static const char* kMastasOwn[] = {"mastas approves", "yes"};
    static const char* kHetrasReactions[] = {"impressive", "not bad", "hm"};
    static const char* kHetrasOwn[] = {"hetras concurs", "yes"};
    static const char* kNoxReactions[] = {"...", "...", "..."};
    static const char* kNoxOwn[] = {"...", "..."};
    static const Bot kBots[kBotCount] = {
        {"Fib", 0, true, 0, 0, 0, false, 1, 16, 0,
         "always dumb - pure random legal moves",
         "fib?", kFibReactions, 3, kFibOwn, 2, "fib wins?!", "fib sad.", "fib draw.", 80},
        {"Jake", 100, false, 1, 200, 0, false, 1, 16, 50,
         "beginner - shallow Stockfish, blunders constantly",
         "hi i'm jake, be nice!", kJakeReactions, 3, kJakeOwn, 2, "i won?!", "gg you got me", "draw ok", 60},
        {"Kram", 200, false, 1, 250, 0, false, 1, 16, 30,
         "shallow Stockfish, blunders often",
         "kram here.", kKramReactions, 3, kKramOwn, 2, "kram wins", "well played", "draw is fine", 50},
        {"Gux", 500, false, 2, 300, 0, false, 1, 16, 12,
         "casual club level",
         "let's play.", kGuxReactions, 3, kGuxOwn, 2, "gux wins!", "good game", "fair draw", 40},
        {"Rokid", 1000, false, 4, 350, 1, false, 1, 16, 0,
         "decent club player",
         "ready when you are.", kRokidReactions, 3, kRokidOwn, 2, "rokid wins", "well played", "draw ok", 30},
        {"Mastas", 1500, false, 0, 500, 20, true, 1, 16, 0,
         "strong club player - UCI_Elo 1500",
         "let's see what you've got.", kMastasReactions, 3, kMastasOwn, 2, "mastas wins", "excellent game", "a draw it is", 20},
        {"Hetras", 2000, false, 0, 800, 20, true, 1, 16, 0,
         "expert strength - UCI_Elo 2000",
         "expect precision.", kHetrasReactions, 3, kHetrasOwn, 2, "hetras wins", "magnificent", "drawn", 15},
        {"Nox", 3200, false, 0, 3000, 20, false, 4, 64, 0,
         "Stockfish at maximum strength",
         "...", kNoxReactions, 3, kNoxOwn, 2, "...", "...", "...", 3},
    };
    return kBots[i % kBotCount];
}

// Status-line text for a bot's strength, e.g. "Elo 2000", "Elo 0",
// "Elo max".
inline const char* botEloText(const Bot& b) {
    static const char* kMax = "max";
    if (b.random) return "Elo 0 (random)";
    if (b.elo >= 3000) return kMax;
    static thread_local char buf[16];
    std::snprintf(buf, sizeof buf, "Elo %d", b.elo);
    return buf;
}
