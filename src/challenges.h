#pragma once
// Learn Challenges: a curated guided course distinct from the 64 puzzles.
// Each challenge teaches one idea with a goal, three progressive hints and an
// explanation shown on solve. Solutions are UCI sequences (odd length: user
// moves at even indices, forced replies at odd indices), starting from the
// side to move in the FEN. Mirrored in data.js CHALLENGES.
#include <array>
#include <string>

struct Challenge {
    const char* track;
    const char* title;
    const char* goal;
    const char* fen;
    int moves;
    std::array<const char*, 5> solution;
    std::array<const char*, 3> hints;
    const char* explain;
};

inline constexpr int kChallengeCount = 18;
inline constexpr int kChallengeTrackCount = 3;
inline constexpr int kChallengeHintCount = 3;

inline const std::array<Challenge, kChallengeCount>& allChallenges() {
    static const std::array<Challenge, kChallengeCount> kChallenges = {{
        // ── Basics ──────────────────────────────────────────────────────
        {"Basics", "Open with the king's pawn",
         "Claim the centre with your first move.",
         "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
         1, {"e2e4", nullptr, nullptr, nullptr, nullptr},
         {"Put a pawn in the middle of the board.",
          "The king's pawn can move two squares from the start.",
          "Play e2e4."},
         "1.e4 claims space in the centre, opens lines for the f1 bishop and d1 queen, and prepares to castle."},

        {"Basics", "Develop with tempo",
         "Develop a knight and attack Black's e5 pawn.",
         "rnbqkbnr/pppp1ppp/8/4p3/4P3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 2",
         1, {"g1f3", nullptr, nullptr, nullptr, nullptr},
         {"Move a knight off the back rank.",
          "The g1 knight jumps to f3.",
          "Play g1f3."},
         "Nf3 develops a piece toward the centre and attacks e5, forcing Black to defend."},

        {"Basics", "Castle to safety",
         "Castle kingside to put your king behind pawns.",
         "r1bqk2r/pppp1ppp/2n2n2/2b1p3/2B1P3/2N2N2/PPPP1PPP/R1BQK2R w KQkq - 0 4",
         1, {"e1g1", nullptr, nullptr, nullptr, nullptr},
         {"Move your king two squares toward the h1 rook.",
          "The king goes from e1 to g1.",
          "Play e1g1 (O-O)."},
         "Castling tucks the king away safely and connects the rooks in one move."},

        {"Basics", "Answer the check",
         "Get out of check by capturing the checking rook.",
         "4k3/8/8/8/8/8/4r3/4K3 w - - 0 1",
         1, {"e1e2", nullptr, nullptr, nullptr, nullptr},
         {"Your king is attacked along the e-file.",
          "The rook on e2 has no defender.",
          "Capture it: e1e2 (Kxe2)."},
         "When in check, capture the attacker if it is safe. Here the rook is undefended, so Kxe2 wins it."},

        {"Basics", "Rescue the knight",
         "Move the attacked knight to a safe central square.",
         "4k3/8/8/8/1b6/2N5/8/7K w - - 0 1",
         1, {"c3d5", nullptr, nullptr, nullptr, nullptr},
         {"Black's bishop on b4 is eyeing your c3 knight.",
          "Find a knight move that leaves the bishop's diagonal.",
          "Play c3d5."},
         "A piece attacked by a less valuable piece should move when it has no good job on that square. Nd5 centralises the knight and escapes the bishop."},

        {"Basics", "Complete development",
         "Develop the b1 knight to c3.",
         "r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 0 3",
         1, {"b1c3", nullptr, nullptr, nullptr, nullptr},
         {"Bring the last minor piece off the back rank.",
          "The b1 knight has a natural square on c3.",
          "Play b1c3."},
         "Nc3 develops quickly, supports the centre and prepares to castle."},

        // ── Tactics ─────────────────────────────────────────────────────
        {"Tactics", "Knight fork",
         "Fork the king and queen, then win the queen.",
         "8/2q1k3/8/8/8/2N5/8/4K3 w - - 0 1",
         3, {"c3d5", "e7e8", "d5c7", nullptr, nullptr},
         {"Look for a knight move that attacks two pieces at once.",
          "The d5 square attacks both e7 and c7.",
          "Play Nd5, and after the king moves take the queen on c7."},
         "A fork attacks two targets with one piece. Nd5 checks the king on e7 while attacking the queen on c7; Black must answer the check and loses the queen."},

        {"Tactics", "Back-rank mate",
         "Mate the trapped king along the eighth rank.",
         "6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1",
         1, {"a1a8", nullptr, nullptr, nullptr, nullptr},
         {"Black's king is trapped behind its own pawns.",
          "Slide the rook to the back rank with check.",
          "Play Ra8# (a1a8)."},
         "The back-rank mate works because the king's own pawns block escape squares. Ra8 delivers check along the open eighth rank and Black has no answer."},

        {"Tactics", "Smothered mate",
         "Deliver smothered mate with the knight.",
         "6rk/6pp/7N/8/8/8/8/6K1 w - - 0 1",
         1, {"h6f7", nullptr, nullptr, nullptr, nullptr},
         {"Black's king is boxed in by its own pieces.",
          "Your knight on h6 can jump to f7.",
          "Play Nf7# (h6f7)."},
         "A smothered mate happens when the king is checked by a knight and cannot move because its own pieces surround it. Nf7# leaves Black with no legal reply."},

        {"Tactics", "Discovered check",
         "Move the knight to uncover a bishop check.",
         "7k/8/8/8/8/2N5/1B6/6K1 w - - 0 1",
         1, {"c3d5", nullptr, nullptr, nullptr, nullptr},
         {"Your bishop on b2 aims at h8 but your knight is in the way.",
          "Any knight move off c3 opens the long diagonal.",
          "Play c3d5 (Nd5+)."},
         "A discovered check happens when moving one piece unblocks an attack from another. Moving the knight off c3 unleashes the bishop's check on h8."},

        {"Tactics", "Protected capture",
         "Win the queen with a protected capture that gives check.",
         "7k/6q1/4N3/8/8/8/1B6/6K1 w - - 0 1",
         1, {"b2g7", nullptr, nullptr, nullptr, nullptr},
         {"The queen on g7 is defended only by the king's proximity.",
          "Your bishop on b2 aims at g7; your knight on e6 guards g7.",
          "Play Bxg7+ (b2g7)."},
         "Bxg7+ wins the queen because the knight on e6 protects the bishop; the king cannot recapture a protected piece."},

        {"Tactics", "Queen fork",
         "Fork the king and rook with a queen check.",
         "4k2r/8/8/8/8/2Q5/8/6K1 w - - 0 1",
         1, {"c3e5", nullptr, nullptr, nullptr, nullptr},
         {"Find a queen check that also attacks the rook on h8.",
          "The e5 square lines up with e8 and h8.",
          "Play Qe5+ (c3e5)."},
         "Qe5+ checks along the e-file and attacks h8 along the diagonal. Black must answer the check and then loses the rook."},

        // ── Endgames ────────────────────────────────────────────────────
        {"Endgames", "Promote the passed pawn",
         "Push the pawn to the last rank and promote.",
         "8/P7/8/8/8/8/8/k6K w - - 0 1",
         1, {"a7a8q", nullptr, nullptr, nullptr, nullptr},
         {"The pawn is one square from promotion.",
          "Move it forward to a8 and choose a queen.",
          "Play a7a8q (a8=Q+)."},
         "A passed pawn with a clear path promotes. Choose a queen unless a knight gives a special check or fork."},

        {"Endgames", "King and pawn advance",
         "Advance the passed pawn with king support.",
         "8/8/8/4k3/8/3K4/4P3/8 w - - 0 1",
         1, {"e2e4", nullptr, nullptr, nullptr, nullptr},
         {"Your king on d3 guards the e4 square.",
          "Push the pawn two squares from e2 to e4.",
          "Play e2e4."},
         "The king guards e4, so the pawn advances safely. In king-and-pawn endgames push with your king nearby."},

        {"Endgames", "Rook mate on the edge",
         "Use your king to cut off escape squares and deliver mate.",
         "7k/5K2/8/8/8/8/8/R7 w - - 0 1",
         1, {"a1h1", nullptr, nullptr, nullptr, nullptr},
         {"The black king is alone on the edge.",
          "Your king on f7 controls g8 and g7.",
          "Slide the rook to h1 for mate: a1h1."},
         "With the king controlling g8 and g7, Rh1# seals the h-file. The king and rook work as a team."},

        {"Endgames", "Queen and king mate",
         "Deliver checkmate with queen and king.",
         "7k/8/7K/8/8/8/8/6Q1 w - - 0 1",
         1, {"g1g7", nullptr, nullptr, nullptr, nullptr},
         {"Use your king to protect the queen near the enemy king.",
          "The g7 square is protected by your king on h6.",
          "Play Qg7# (g1g7)."},
         "The queen gives check on g7 while your king protects it; the king has no escape because your king covers h7 and the queen covers g8."},

        {"Endgames", "Block the passed pawn",
         "Block the passed pawn with your king.",
         "8/4k3/8/4P3/8/8/8/K7 b - - 0 1",
         1, {"e7e6", nullptr, nullptr, nullptr, nullptr},
         {"Step in front of the pawn.",
          "Move the king to e6.",
          "Play e7e6."},
         "The king on e6 blocks the pawn and attacks it; the pawn cannot advance or be defended, so it falls next move."},

        {"Endgames", "Two-rook ladder mate",
         "Use the two-rook ladder to mate on the back rank.",
         "7k/R7/8/8/8/8/8/1R5K w - - 0 1",
         1, {"b1b8", nullptr, nullptr, nullptr, nullptr},
         {"One rook cuts off the seventh rank.",
          "Bring the other rook to b8 with check.",
          "Play Rb8# (b1b8)."},
         "The rook on a7 controls the escape squares h7 and g7; Rb8# checks along the eighth rank and leaves Black no move."},
    }};
    return kChallenges;
}

inline const Challenge& challengeAt(int i) {
    return allChallenges()[static_cast<size_t>(
        (i % kChallengeCount + kChallengeCount) % kChallengeCount)];
}

inline int challengeSolutionLen(const Challenge& c) {
    int n = 0;
    while (n < static_cast<int>(c.solution.size()) && c.solution[n] != nullptr) ++n;
    return n;
}

inline std::string challengeTrackName(int track) {
    static const char* const kTracks[kChallengeTrackCount] = {"Basics", "Tactics", "Endgames"};
    int idx = ((track % kChallengeTrackCount) + kChallengeTrackCount) % kChallengeTrackCount;
    return kTracks[idx];
}

inline int challengeTrackIndex(const Challenge& c) {
    for (int i = 0; i < kChallengeTrackCount; ++i)
        if (challengeTrackName(i) == (c.track ? c.track : "")) return i;
    return 0;
}
