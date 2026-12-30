// Named opponents for "play a bot" (menu [2]) and Blindfold ([4]).
//
// The roster replaces the old Easy/Normal/Hard difficulty levels: every bot
// is a Stockfish configuration (UCI options + search limits), except Fib,
// which always blunders with the worst-scoring legal move and needs no engine
// at all. Elo numbers are approximate targets on Stockfish's own scale
// (UCI_Elo is calibrated 1320-3190; below that the bots lean on Skill Level,
// shallow depth, short move time and deliberate blunders) — human ratings
// differ, treat the ladder as steps, not ratings. The streamer clones also
// carry their real ratings and signature opening lines (see main.cpp/app.js
// botBookMove/bookMove): Alien Gambit, Queen's Gambit, London/Stafford,
// Bongcloud and Anny's 1.d4 + c4.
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

inline constexpr int kBotCount = 21;
inline constexpr int kDefaultBot = 20;  // Nox: keep full-strength default

inline const Bot& botAt(int i) {
    static const char* kFibReactions[] = {"uh", "fib fib fib?", "oops"};
    static const char* kFibOwn[] = {"fib!", "..."};
    static const char* kJakeReactions[] = {"nice!", "cool!", "wow"};
    static const char* kJakeOwn[] = {"jake did it!", "ok"};
    static const char* kKramReactions[] = {"good", "hmm", "interesting"};
    static const char* kKramOwn[] = {"kram thinks", "yes"};
    static const char* kJackyReactions[] = {"woah", "ok!", "hmm"};
    static const char* kJackyOwn[] = {"jacky got this", "sure"};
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
    static const char* kAnnyReactions[] = {"haha", "wild", "no way"};
    static const char* kAnnyOwn[] = {"mum's openings", "dad's style"};
    static const char* kRittyReactions[] = {"ALIEN!", "chest thump", "my legacy"};
    static const char* kRittyOwn[] = {"alien gambit", "martian next"};
    static const char* kMevyReactions[] = {"rook!", "nice", "hope chess"};
    static const char* kMevyOwn[] = {"queen's gambit time", "botez gambit?"};
    static const char* kRosyReactions[] = {"oh no", "stafford!", "calm down"};
    static const char* kRosyOwn[] = {"london again", "natural move"};
    static const char* kHikuReactions[] = {"bongcloud", "literally don't care", "ez"};
    static const char* kHikuOwn[] = {"speed run", "adoption time"};
    static const char* kMageyReactions[] = {"merciless", "...", "normal person"};
    static const char* kMageyOwn[] = {"unpleasant moves", "counterattack"};
    static const char* kOroReactions[] = {"clean", "ok", "nice"};
    static const char* kOroOwn[] = {"oro holds", "yes"};
    static const char* kPyxReactions[] = {"sharp", "good", "hmm"};
    static const char* kPyxOwn[] = {"pyx sees it", "ok"};
    static const char* kSableReactions[] = {"strong", "careful", "interesting"};
    static const char* kSableOwn[] = {"sable concurs", "yes"};
    static const char* kTarnReactions[] = {"impressive", "solid", "hm"};
    static const char* kTarnOwn[] = {"tarn agrees", "fine"};
    static const char* kValeReactions[] = {"excellent", "not bad", "hmm"};
    static const char* kValeOwn[] = {"vale approves", "ok"};
    static const char* kRuneReactions[] = {"flawless", "precision", "..."};
    static const char* kRuneOwn[] = {"rune concurs", "..."};
    static const Bot kBots[kBotCount] = {
        {"Fib", 0, true, 0, 0, 0, false, 1, 16, 100,
         "always blunders - picks the worst legal move, no engine needed",
         "fib?", kFibReactions, 3, kFibOwn, 2, "fib wins?!", "fib sad.", "fib draw.", 80},
        {"Jake", 100, false, 1, 150, 0, false, 1, 16, 80,
         "beginner - shallow Stockfish, blunders constantly",
         "hi i'm jake, be nice!", kJakeReactions, 3, kJakeOwn, 2, "i won?!", "gg you got me", "draw ok", 60},
        {"Kram", 200, false, 1, 180, 0, false, 1, 16, 55,
         "shallow Stockfish, blunders often",
         "kram here.", kKramReactions, 3, kKramOwn, 2, "kram wins", "well played", "draw is fine", 50},
        {"Jacky", 350, false, 1, 200, 0, false, 1, 16, 45,
         "beginner plus - shallow Stockfish, blunders often",
         "jacky here!", kJackyReactions, 3, kJackyOwn, 2, "jacky wins?!", "gg well played", "draw ok", 55},
        {"Gux", 500, false, 2, 250, 0, false, 1, 16, 20,
         "casual club level",
         "let's play.", kGuxReactions, 3, kGuxOwn, 2, "gux wins!", "good game", "fair draw", 40},
        {"Rokid", 1000, false, 3, 350, 1, false, 1, 16, 8,
         "decent club player",
         "ready when you are.", kRokidReactions, 3, kRokidOwn, 2, "rokid wins", "well played", "draw ok", 30},
        {"Mastas", 1500, false, 0, 500, 20, true, 1, 16, 0,
         "strong club player - UCI_Elo 1500",
         "let's see what you've got.", kMastasReactions, 3, kMastasOwn, 2, "mastas wins", "excellent game", "a draw it is", 20},
        {"Hetras", 2000, false, 0, 800, 20, true, 1, 16, 0,
         "expert strength - UCI_Elo 2000",
         "expect precision.", kHetrasReactions, 3, kHetrasOwn, 2, "hetras wins", "magnificent", "drawn", 15},
        {"Oro", 2100, false, 0, 900, 20, true, 1, 16, 0,
         "club champion - UCI_Elo 2100",
         "oro is ready.", kOroReactions, 3, kOroOwn, 2, "oro wins", "good game", "fair draw", 12},
        {"Anny", 2150, false, 0, 600, 20, true, 1, 16, 0,
         "WFM streamer - mum's openings dad's style",
         "mum's openings dad's style.", kAnnyReactions, 3, kAnnyOwn, 2, "anny wins aggressive", "gg wholesome", "fun draw", 65},
        {"Pyx", 2300, false, 0, 1100, 20, true, 1, 16, 0,
         "strong club - UCI_Elo 2300",
         "pyx at your service.", kPyxReactions, 3, kPyxOwn, 2, "pyx wins", "well played", "draw ok", 10},
        {"Mevy", 2400, false, 0, 700, 20, true, 1, 16, 0,
         "IM teacher - Queen's Gambit and rook sacrifices",
         "queen's gambit time.", kMevyReactions, 3, kMevyOwn, 2, "AND HE SACRIFICED THE ROOOOOKKK", "hope chess gg", "draw accepted", 60},
        {"Rosy", 2423, false, 0, 700, 20, true, 1, 16, 0,
         "IM calm traps - Stafford Gambit London Oh no",
         "oh no my queen.", kRosyReactions, 3, kRosyOwn, 2, "oh no my queen wins", "natural move gg", "calm draw", 40},
        {"Sable", 2500, false, 0, 1300, 20, true, 1, 16, 0,
         "master candidate - UCI_Elo 2500",
         "sable watching.", kSableReactions, 3, kSableOwn, 2, "sable wins", "excellent game", "a draw it is", 8},
        {"Ritty", 2530, false, 0, 750, 20, true, 1, 16, 0,
         "CM streamer - Alien Gambit showman",
         "Alien gambit my gambit my legacy.", kRittyReactions, 3, kRittyOwn, 2, "MY GAMBIT MY LEGACY", "bamboozled gg", "aliens draw", 75},
        {"Tarn", 2700, false, 0, 1500, 20, true, 1, 16, 0,
         "international master - UCI_Elo 2700",
         "tarn awaits.", kTarnReactions, 3, kTarnOwn, 2, "tarn wins", "magnificent", "drawn", 6},
        {"Hiku", 2792, false, 0, 900, 20, true, 1, 16, 0,
         "GM blitz king - Bongcloud troll don't care",
         "literally don't care.", kHikuReactions, 3, kHikuOwn, 2, "ADOPTED GG", "ez gg", "speedrun draw", 25},
        {"Magey", 2882, false, 0, 1300, 20, true, 1, 16, 0,
         "GOAT world champion - merciless unpleasant moves",
         "be merciless.", kMageyReactions, 3, kMageyOwn, 2, "MERCILESS WIN", "normal person gg", "balance draw", 5},
        {"Vale", 2900, false, 0, 1700, 20, true, 1, 16, 0,
         "grandmaster level - UCI_Elo 2900",
         "vale is focused.", kValeReactions, 3, kValeOwn, 2, "vale wins", "superb", "draw ok", 5},
        {"Rune", 3100, false, 0, 1900, 20, true, 1, 16, 0,
         "super grandmaster - UCI_Elo 3100",
         "rune calculates.", kRuneReactions, 3, kRuneOwn, 2, "rune wins", "brilliant", "drawn", 4},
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
    if (b.elo >= 3200) return kMax;
    static thread_local char buf[16];
    std::snprintf(buf, sizeof buf, "Elo %d", b.elo);
    return buf;
}
