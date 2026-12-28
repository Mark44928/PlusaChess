#pragma once
#include <array>
#include <string>

struct Puzzle { const char* fen; const char* tier; const char* title; int moves; std::array<const char*, 7> solution; };
inline constexpr int kPuzzleCount = 64;
inline const Puzzle& puzzleAt(int i);
inline const std::array<Puzzle, kPuzzleCount>& allPuzzles() {
    static const std::array<Puzzle, kPuzzleCount> kPuzzles = {{
        {"1k6/8/1K6/8/P7/2P5/8/3Q4 w - - 0 1", "Easy", "Puzzle 1 - Easy (mate in 1)", 1, {"d1d8", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"8/8/k1K1Q3/7P/8/8/2P5/8 w - - 0 1", "Easy", "Puzzle 2 - Easy (mate in 1)", 1, {"e6a2", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"k7/P7/8/1Q6/8/7K/2P5/8 w - - 0 1", "Easy", "Puzzle 3 - Easy (mate in 1)", 1, {"b5b8", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"8/8/3P4/8/3P4/2K5/7Q/k7 w - - 0 1", "Easy", "Puzzle 4 - Easy (mate in 1)", 1, {"h2b2", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"k7/P7/1Q6/8/3K4/8/8/8 w - - 0 1", "Easy", "Puzzle 5 - Easy (mate in 1)", 1, {"b6b8", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"4k3/8/5K2/1P3Q2/6P1/8/8/8 w - - 0 1", "Easy", "Puzzle 6 - Easy (mate in 1)", 1, {"f5c8", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"8/8/8/5k1K/5P2/5P2/8/Q7 w - - 0 1", "Easy", "Puzzle 7 - Easy (mate in 1)", 1, {"a1e5", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"8/5P2/8/8/8/7Q/2K1P3/k7 w - - 0 1", "Easy", "Puzzle 8 - Easy (mate in 1)", 1, {"h3a3", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"k7/8/2K5/8/PQ6/8/8/8 w - - 0 1", "Easy", "Puzzle 9 - Easy (mate in 1)", 1, {"b4b7", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"6k1/Q7/7P/8/8/1KP5/8/8 w - - 0 1", "Easy", "Puzzle 10 - Easy (mate in 1)", 1, {"a7g7", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"8/4P3/8/8/6Q1/1P6/2K5/k7 w - - 0 1", "Easy", "Puzzle 11 - Easy (mate in 1)", 1, {"g4a4", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"2K5/kP6/8/8/1Q5P/8/8/8 w - - 0 1", "Easy", "Puzzle 12 - Easy (mate in 1)", 1, {"b4a5", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"8/8/1Q6/8/3P4/5K1k/8/8 w - - 0 1", "Easy", "Puzzle 13 - Easy (mate in 1)", 1, {"b6h6", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"8/8/8/6Q1/P7/2K5/8/3k4 w - - 0 1", "Easy", "Puzzle 14 - Easy (mate in 1)", 1, {"g5d2", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"4k3/Q7/5P2/8/8/8/7P/4K3 w - - 0 1", "Easy", "Puzzle 15 - Easy (mate in 1)", 1, {"a7e7", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"8/2Q5/k7/2P5/4P3/3K4/8/8 w - - 0 1", "Easy", "Puzzle 16 - Easy (mate in 1)", 1, {"c7b6", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"8/8/1P3K2/7k/5Q2/8/8/8 w - - 0 1", "Easy", "Puzzle 17 - Easy (mate in 1)", 1, {"f4g5", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"2k5/6P1/1K4Q1/8/8/8/8/8 w - - 0 1", "Easy", "Puzzle 18 - Easy (mate in 1)", 1, {"g6e8", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"8/k1K5/P7/4P3/8/8/6Q1/8 w - - 0 1", "Easy", "Puzzle 19 - Easy (mate in 1)", 1, {"g2b7", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"8/3K4/8/8/4P3/7k/5Q1P/8 w - - 0 1", "Easy", "Puzzle 20 - Easy (mate in 1)", 1, {"f2g3", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"4k3/4q3/3K4/8/8/8/8/4R3 w - - 0 1", "Easy", "Puzzle 21 - Easy (pin the queen to the king)", 1, {"e1e7", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"4k3/8/8/4q3/8/8/8/4R1K1 w - - 0 1", "Easy", "Puzzle 22 - Easy (take the hanging queen)", 1, {"e1e5", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"1r5k/1KP5/8/8/8/8/8/8 w - - 0 1", "Easy", "Puzzle 23 - Easy (promote capturing the rook)", 1, {"c7b8q", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"5k2/7r/8/8/8/3B4/8/4K3 w - - 0 1", "Easy", "Puzzle 24 - Easy (bishop takes the loose rook)", 1, {"d3h7", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"8/P7/2K5/8/8/8/8/6k1 w - - 0 1", "Easy", "Puzzle 25 - Easy (promote the passed pawn)", 1, {"a7a8q", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"r3k3/8/8/1N6/8/8/8/4K3 w - - 0 1", "Easy", "Puzzle 26 - Easy (fork the king and rook)", 3, {"b5c7", "e8d7", "c7a8", nullptr, nullptr, nullptr, nullptr}},
        {"7k/8/3q3N/8/8/8/8/4K3 w - - 0 1", "Easy", "Puzzle 27 - Easy (knight fork on king and queen)", 3, {"h6f7", "h8g8", "f7d6", nullptr, nullptr, nullptr, nullptr}},
        {"7k/8/1r3r2/8/5N2/8/8/4K3 w - - 0 1", "Medium", "Puzzle 28 - Medium (knight forks both rooks)", 1, {"f4d5", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"1Q6/3P4/5p2/8/4R3/1KPk4/6R1/8 w - - 0 1", "Medium", "Puzzle 29 - Medium (mate in 2)", 3, {"e4d4", "d3e3", "b8g3", nullptr, nullptr, nullptr, nullptr}},
        {"7R/4p3/5k2/Q7/BP6/8/7B/2K5 w - - 0 1", "Medium", "Puzzle 30 - Medium (mate in 2)", 3, {"a5e5", "f6g6", "a4e8", nullptr, nullptr, nullptr, nullptr}},
        {"8/2p5/1Q3K1P/8/1P6/pB6/2R2pk1/8 w - - 0 1", "Medium", "Puzzle 31 - Medium (mate in 2)", 3, {"b6f2", "g2h1", "b3d5", nullptr, nullptr, nullptr, nullptr}},
        {"8/8/8/6B1/1k6/2R5/1P4pQ/4KR2 w - - 0 1", "Medium", "Puzzle 32 - Medium (mate in 2)", 3, {"h2b8", "b4a4", "c3a3", nullptr, nullptr, nullptr, nullptr}},
        {"8/3K4/4p2p/6P1/8/6Q1/6pB/Bk6 w - - 0 1", "Medium", "Puzzle 33 - Medium (mate in 2)", 3, {"g3b3", "b1a1", "h2e5", nullptr, nullptr, nullptr, nullptr}},
        {"8/5P2/3p4/1K1p2Q1/6Bp/5R2/1P6/k7 w - - 0 1", "Medium", "Puzzle 34 - Medium (mate in 2)", 3, {"g5c1", "a1a2", "f3a3", nullptr, nullptr, nullptr, nullptr}},
        {"3BK1k1/1pP5/1Q4p1/8/8/4P3/8/2R5 w - - 0 1", "Medium", "Puzzle 35 - Medium (mate in 2)", 3, {"b6g6", "g8h8", "d8f6", nullptr, nullptr, nullptr, nullptr}},
        {"2B5/k2KP1p1/4B3/8/3R4/8/8/5Q2 w - - 0 1", "Medium", "Puzzle 36 - Medium (mate in 2)", 3, {"f1a6", "a7b8", "d4b4", nullptr, nullptr, nullptr, nullptr}},
        {"2Q5/8/8/8/8/B7/Kp1k2P1/4R3 w - - 0 1", "Medium", "Puzzle 37 - Medium (mate in 2)", 3, {"a3b4", "d2d3", "c8c3", nullptr, nullptr, nullptr, nullptr}},
        {"8/2P2B2/1K5k/8/3p4/3p3p/B4Q2/8 w - - 0 1", "Medium", "Puzzle 38 - Medium (mate in 2)", 3, {"f2f6", "h6h7", "f7g8", nullptr, nullptr, nullptr, nullptr}},
        {"8/8/8/1ppQ4/1k3KP1/R1p5/P7/2R2B2 w - - 0 1", "Medium", "Puzzle 39 - Medium (mate in 2)", 3, {"c1b1", "b4a3", "d5b3", nullptr, nullptr, nullptr, nullptr}},
        {"4R3/2p5/Q6K/3k4/3B4/2P2p2/2p5/8 w - - 0 1", "Medium", "Puzzle 40 - Medium (mate in 2)", 3, {"a6b5", "d5d6", "d4e5", nullptr, nullptr, nullptr, nullptr}},
        {"K7/p7/8/4k3/2Pp2QR/B7/7p/2R5 w - - 0 1", "Medium", "Puzzle 41 - Medium (mate in 2)", 3, {"h4h5", "e5f6", "c1f1", nullptr, nullptr, nullptr, nullptr}},
        {"3k4/Q1p4p/R7/8/2P2R2/1R1K4/8/8 w - - 0 1", "Medium", "Puzzle 42 - Medium (mate in 2)", 3, {"b3b8", "d8d7", "f4f7", nullptr, nullptr, nullptr, nullptr}},
        {"5KB1/3R1Q2/8/1R6/8/p3P3/p5k1/8 w - - 0 1", "Medium", "Puzzle 43 - Medium (mate in 2)", 3, {"b5g5", "g2h1", "f7h5", nullptr, nullptr, nullptr, nullptr}},
        {"8/8/4q3/4k3/8/8/8/R6K w - - 0 1", "Medium", "Puzzle 44 - Medium (skewer the queen)", 3, {"a1e1", "e5f5", "e1e6", nullptr, nullptr, nullptr, nullptr}},
        {"8/8/1r1k4/8/2P5/1N6/8/7K w - - 0 1", "Medium", "Puzzle 45 - Medium (pawn fork wins the rook)", 3, {"c4c5", "d6e6", "c5b6", nullptr, nullptr, nullptr, nullptr}},
        {"7r/6k1/8/8/8/8/8/2B1K3 w - - 0 1", "Medium", "Puzzle 46 - Medium (bishop skewer on king and rook)", 3, {"c1b2", "g7g6", "b2h8", nullptr, nullptr, nullptr, nullptr}},
        {"3q3k/8/8/8/8/8/8/K3R3 w - - 0 1", "Medium", "Puzzle 47 - Medium (rook fork on king and queen)", 3, {"e1e8", "h8g7", "e8d8", nullptr, nullptr, nullptr, nullptr}},
        {"8/4k3/8/4K3/4P3/8/8/8 w - - 0 1", "Hard", "Puzzle 48 - Hard (take the opposition)", 1, {"e5d5", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr}},
        {"8/4q1k1/8/8/3N4/8/1B6/K7 w - - 0 1", "Hard", "Puzzle 49 - Hard (double check and fork the queen)", 3, {"d4f5", "g7f8", "f5e7", nullptr, nullptr, nullptr, nullptr}},
        {"4r2B/8/2pP4/4p3/4k1K1/8/5R2/3Q4 w - - 0 1", "Hard", "Puzzle 50 - Hard (mate in 3)", 5, {"d1c2", "e4e3", "c2d2", "e3e4", "f2e2", nullptr, nullptr}},
        {"8/6p1/4R3/1K3B2/B2QpN2/pP4p1/8/3r1k2 w - - 0 1", "Hard", "Puzzle 51 - Hard (mate in 3)", 5, {"d4d1", "f1f2", "d1e2", "f2g1", "e2g2", nullptr, nullptr}},
        {"8/3QP3/3R3p/B6K/8/8/p5B1/k7 w - - 0 1", "Hard", "Puzzle 52 - Hard (mate in 3)", 5, {"a5c3", "a1b1", "g2e4", "b1c1", "d6d1", nullptr, nullptr}},
        {"8/2k5/6p1/p3RQ2/7B/5B1p/1K5P/8 w - - 0 1", "Hard", "Puzzle 53 - Hard (mate in 3)", 5, {"f5f7", "c7b6", "h4f2", "b6a6", "f3e2", nullptr, nullptr}},
        {"4Q3/1k1p4/1P1K2p1/6R1/8/5pBp/8/2B5 w - - 0 1", "Hard", "Puzzle 54 - Hard (mate in 3)", 5, {"e8d7", "b7a6", "d7c8", "a6b6", "c1e3", nullptr, nullptr}},
        {"2B5/r1R2P2/3B2K1/8/8/3Q3p/3p4/6k1 w - - 0 1", "Hard", "Puzzle 55 - Hard (mate in 3)", 5, {"d3g3", "g1f1", "f7f8q", "f1e2", "c8g4", nullptr, nullptr}},
        {"6k1/3B4/4p2P/1R6/2p2p2/4Q3/2N5/5K2 w - - 0 1", "Hard", "Puzzle 56 - Hard (mate in 3)", 5, {"e3e6", "g8h7", "e6f7", "h7h6", "b5h5", nullptr, nullptr}},
        {"5k2/8/3Kp1pR/4N3/2Q4B/5pP1/B2p4/7r w - - 0 1", "Hard", "Puzzle 57 - Hard (mate in 3)", 5, {"c4c8", "f8g7", "h6g6", "g7h7", "c8g8", nullptr, nullptr}},
        {"8/3k4/2Rp4/5p2/8/2K1BPQ1/7p/3B4 w - - 0 1", "Hard", "Puzzle 58 - Hard (mate in 3)", 5, {"g3d6", "d7e8", "d6e6", "e8d8", "e3g5", nullptr, nullptr}},
        {"8/3k2r1/1P4p1/8/1NR5/2pK4/7Q/5B2 w - - 0 1", "Hard", "Puzzle 59 - Hard (mate in 3)", 5, {"c4c7", "d7e6", "f1h3", "e6f6", "h2f4", nullptr, nullptr}},
        {"7R/5Bk1/4Q1p1/1N2P3/B1p5/3p4/8/2K5 w - - 0 1", "Hard", "Puzzle 60 - Hard (mate in 3)", 5, {"h8h7", "g7h7", "e6g6", "h7h8", "g6h6", nullptr, nullptr}},
        {"6k1/2KQ3p/1R2pB2/8/3P4/6p1/6r1/8 w - - 0 1", "Hard", "Puzzle 61 - Hard (mate in 3)", 5, {"d7e6", "g8f8", "e6e7", "f8g8", "b6b8", nullptr, nullptr}},
        {"6kr/1R6/8/p2pP3/8/1Q1K4/p7/5B2 w - - 0 1", "Hard", "Puzzle 62 - Hard (mate in 3)", 5, {"b3d5", "g8f8", "d5c5", "f8e8", "c5e7", nullptr, nullptr}},
        {"k7/5p1K/p1P5/2BR4/2Q5/1p6/3p4/8 w - - 0 1", "Hard", "Puzzle 63 - Hard (mate in 3)", 5, {"c4a6", "a8b8", "c5a7", "b8c7", "d5d7", nullptr, nullptr}},
        {"3r4/1p1p4/6K1/N7/4Pk2/5B2/5R2/3Q4 w - - 0 1", "Hard", "Puzzle 64 - Hard (mate in 3)", 5, {"f3g4", "f4e3", "d1d2", "e3e4", "f2e2", nullptr, nullptr}},
    }};
    return kPuzzles;
}
inline std::string puzzleGoal(const Puzzle& p) {
    const std::string title = p.title ? p.title : "";
    const auto open = title.find('(');
    const auto close = title.rfind(')');
    if (open != std::string::npos && close != std::string::npos && close > open + 1)
        return title.substr(open + 1, close - open - 1);
    return "find the move";
}
inline constexpr int kPuzzleOldToNew[kPuzzleCount] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 25, 20, 43, 48, 21, 22, 44, 26, 45, 46, 23, 24, 47, 27};
inline const Puzzle& puzzleAt(int i) {
    return allPuzzles()[static_cast<size_t>((i % kPuzzleCount + kPuzzleCount) % kPuzzleCount)];
}
