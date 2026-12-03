#pragma once
#include <array>
#include <cstdint>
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

class ChessBoard {
public:
    ChessBoard();
    void reset();

    Piece at(Square sq) const { return board_[sq.row][sq.col]; }
    bool isInside(Square sq) const {
        return sq.row >= 0 && sq.row < 8 && sq.col >= 0 && sq.col < 8;
    }

    Side sideToMove() const { return side_; }
    void setSideToMove(Side c) { side_ = c; }

    // Direct square access (used by tests to set up positions).
    void setPiece(int r, int c, Piece p) { board_[r][c] = p; }

    // Generate all legal moves for the current position.
    std::vector<Move> legalMoves() const;
    std::vector<Move> legalMovesForColor(Side c) const;

    // Apply a move (assumes it is legal).
    void makeMove(const Move& m);

    bool isCheck(Side c) const;
    bool isCheckmate(Side c) const;
    bool isStalemate(Side c) const;

    // Draw rules (FIDE 5.2.2 / 9.2 / 9.3).
    bool insufficientMaterial() const;  // dead position: no mate possible
    int halfmoveClock() const { return halfmoveClock_; }  // plies since pawn move/capture
    // Position identity for repetition (board + side + castling + en passant).
    std::string positionKey() const;

    // FEN-like simple serialization for the smoke test.
    std::string fen() const;

    // Last move (for highlighting).
    Move lastMove() const { return last_; }
    bool hasLastMove() const { return hasLast_; }

private:
    std::array<std::array<Piece, 8>, 8> board_{};
    Side side_ = Side::White;
    Move last_;
    bool hasLast_ = false;
    int halfmoveClock_ = 0;

    // Castling rights.
    bool wK_ = true, wQ_ = true, bK_ = true, bQ_ = true;
    Square enPassantTarget_ {-1, -1};
    bool hasEnPassant_ = false;

    bool isSquareAttacked(Square sq, Side byColor) const;
    std::vector<Move> pseudoMoves(Side c) const;
    void makeMoveUnchecked(const Move& m);
    bool inCheckAfterMake(const Move& m, Side c) const;
    PieceType pieceAt(int r, int c) const;
    Side colorAt(int r, int c) const;
    const char* pieceChar(Piece p) const;
};

}  // namespace plusachess