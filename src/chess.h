#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace plusachess {

enum class Side : std::uint8_t { White = 0, Black = 1 };

enum class PieceType : std::uint8_t {
    Empty = 0,
    Pawn,
    Knight,
    Bishop,
    Rook,
    Queen,
    King,
};

struct Square {
    int row = 0;  // 0 = rank 8 (top), 7 = rank 1 (bottom)
    int col = 0;  // 0 = file a, 7 = file h
};

inline bool operator==(const Square& a, const Square& b) {
    return a.row == b.row && a.col == b.col;
}

inline bool operator!=(const Square& a, const Square& b) {
    return !(a == b);
}

struct Move {
    Square from;
    Square to;
    PieceType promotion = PieceType::Empty;  // set for pawn promotion
    bool castle = false;                     // king-side or queen-side
    bool enPassant = false;
};

struct Piece {
    PieceType type = PieceType::Empty;
    Side color = Side::White;
};

// Board + complete FIDE rules. The rules authority is the vendored
// chess-library (third_party/chess.hpp, MIT; perft-verified), wrapped here so
// the game keeps its small stable API. There is NO built-in AI: the opponent
// is an external Stockfish over UCI (src/uci.h).
class ChessBoard {
public:
    ChessBoard();
    ~ChessBoard();
    ChessBoard(const ChessBoard& other);
    ChessBoard& operator=(const ChessBoard& other);
    ChessBoard(ChessBoard&&) noexcept;
    ChessBoard& operator=(ChessBoard&&) noexcept;

    void reset();

    Piece at(Square sq) const;
    bool isInside(Square sq) const {
        return sq.row >= 0 && sq.row < 8 && sq.col >= 0 && sq.col < 8;
    }

    Side sideToMove() const;

    // Generate all legal moves for the side to move.
    std::vector<Move> legalMoves() const;

    // Apply a move (assumes it is legal; an illegal move is a no-op).
    void makeMove(const Move& m);

    // Check state. isCheck works for either color; mate/stalemate are
    // evaluated for the side to move (the library's move generation is
    // side-to-move bound, and every caller passes sideToMove()).
    bool isCheck(Side c) const;
    bool isCheckmate(Side c) const;
    bool isStalemate(Side c) const;

    // Draw rules (FIDE 5.2.2 / 9.2 / 9.3).
    bool insufficientMaterial() const;  // dead position: no mate possible
    int halfmoveClock() const;          // plies since pawn move/capture
    // Position identity for repetition (board + side + castling + live ep).
    std::string positionKey() const;

    // FEN-like simple serialization (placement + side) for the smoke test.
    std::string fen() const;

    // Full six-field FEN: placement, side, castling, en passant,
    // halfmove clock, fullmove number. The ep field always names the target
    // of the last double push (the library filters unreachable targets out
    // of its own FEN; this game's export convention predates that).
    std::string fullFen() const;

    // Parse a full or partial FEN (4 to 6 space-separated fields) and load
    // it. Returns false (leaving the board untouched) on any malformed
    // input, a missing king, or an impossible position count.
    bool setFen(const std::string& fen);

    // Standard Algebraic Notation for a legal move in the current position
    // (e.g. "Nf3", "exd5", "O-O", "e8=Q", "Qh4#"). The move must belong to
    // the side to move; disambiguation and check/mate suffixes are derived
    // from the position. Returns "" for a move that matches nothing.
    std::string moveToSan(const Move& m) const;

    // Locate the king of the given color ({-1, -1} if absent).
    Square findKing(Side c) const;

    // Fullmove number (increments after every Black move).
    int fullmoveNumber() const;

    // Parse a coordinate move ("e2e4", or "e2-e4") and match it against the
    // board's legal moves. Returns false for malformed input (bad squares,
    // wrong length, trailing characters) or for illegal moves. A promotion
    // input ("e7e8") matches the first generated promotion (a queen); the
    // caller refines the piece through the promotion picker.
    bool parseMove(const std::string& str, Move& out) const;

    // Last move (for highlighting).
    Move lastMove() const { return last_; }
    bool hasLastMove() const { return hasLast_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    Move last_;
    bool hasLast_ = false;
};

// Build a complete PGN document (seven-tag roster + wrapped movetext +
// result). firstSide/firstFullmove describe the position the game started
// from, so games that begin with Black to move are numbered correctly
// (e.g. "20... d5 21. c4").
std::string buildPgn(const std::vector<std::string>& sans,
                     const std::string& resultTag,
                     Side firstSide,
                     int firstFullmove,
                     const std::string& whiteName,
                     const std::string& blackName,
                     const std::string& opening = "");

}  // namespace plusachess