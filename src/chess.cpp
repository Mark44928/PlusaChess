#include "chess.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace plusachess {

namespace {
const int KNIGHT_DELTAS[8][2] = {{-2,-1},{-2,1},{-1,-2},{-1,2},{1,-2},{1,2},{2,-1},{2,1}};
const int BISHOP_DIRS[4][2] = {{-1,-1},{-1,1},{1,-1},{1,1}};
const int ROOK_DIRS[4][2] = {{-1,0},{1,0},{0,-1},{0,1}};
const int KING_DIRS[8][2] = {{-1,-1},{-1,0},{-1,1},{0,-1},{0,1},{1,-1},{1,0},{1,1}};
}  // namespace

ChessBoard::ChessBoard() { reset(); }

void ChessBoard::reset() {
    for (auto& row : board_) row.fill(Piece{PieceType::Empty, Side::White});
    // Back rank
    const PieceType back[] = {PieceType::Rook, PieceType::Knight, PieceType::Bishop,
                              PieceType::Queen, PieceType::King, PieceType::Bishop,
                              PieceType::Knight, PieceType::Rook};
    for (int c = 0; c < 8; ++c) {
        board_[0][c] = Piece{back[c], Side::Black};
        board_[1][c] = Piece{PieceType::Pawn, Side::Black};
        board_[6][c] = Piece{PieceType::Pawn, Side::White};
        board_[7][c] = Piece{back[c], Side::White};
    }
    side_ = Side::White;
    wK_ = wQ_ = bK_ = bQ_ = true;
    hasEnPassant_ = false;
    enPassantTarget_ = {-1, -1};
    hasLast_ = false;
    halfmoveClock_ = 0;
}

PieceType ChessBoard::pieceAt(int r, int c) const { return board_[r][c].type; }
Side ChessBoard::colorAt(int r, int c) const { return board_[r][c].color; }

bool ChessBoard::isSquareAttacked(Square sq, Side byColor) const {
    // Pawn attacks
    int pawnDir = (byColor == Side::White) ? 1 : -1;  // white pawns attack "up" (decreasing row)
    for (int dc : {-1, 1}) {
        int r = sq.row + pawnDir;
        int c = sq.col + dc;
        if (isInside({r, c}) && pieceAt(r, c) == PieceType::Pawn && colorAt(r, c) == byColor)
            return true;
    }
    // Knight
    for (auto& d : KNIGHT_DELTAS) {
        int r = sq.row + d[0], c = sq.col + d[1];
        if (isInside({r, c}) && pieceAt(r, c) == PieceType::Knight && colorAt(r, c) == byColor)
            return true;
    }
    // King
    for (auto& d : KING_DIRS) {
        int r = sq.row + d[0], c = sq.col + d[1];
        if (isInside({r, c}) && pieceAt(r, c) == PieceType::King && colorAt(r, c) == byColor)
            return true;
    }
    // Sliding: bishop/queen
    for (auto& d : BISHOP_DIRS) {
        int r = sq.row + d[0], c = sq.col + d[1];
        while (isInside({r, c})) {
            PieceType t = pieceAt(r, c);
            if (t != PieceType::Empty) {
                if (colorAt(r, c) == byColor && (t == PieceType::Bishop || t == PieceType::Queen))
                    return true;
                break;
            }
            r += d[0]; c += d[1];
        }
    }
    // Sliding: rook/queen
    for (auto& d : ROOK_DIRS) {
        int r = sq.row + d[0], c = sq.col + d[1];
        while (isInside({r, c})) {
            PieceType t = pieceAt(r, c);
            if (t != PieceType::Empty) {
                if (colorAt(r, c) == byColor && (t == PieceType::Rook || t == PieceType::Queen))
                    return true;
                break;
            }
            r += d[0]; c += d[1];
        }
    }
    return false;
}

bool ChessBoard::isCheck(Side c) const {
    // Find king
    int kr = -1, kc = -1;
    for (int r = 0; r < 8; ++r)
        for (int cc = 0; cc < 8; ++cc)
            if (pieceAt(r, cc) == PieceType::King && colorAt(r, cc) == c) { kr = r; kc = cc; }
    if (kr < 0) return false;
    Side enemy = (c == Side::White) ? Side::Black : Side::White;
    return isSquareAttacked({kr, kc}, enemy);
}

std::vector<Move> ChessBoard::pseudoMoves(Side c) const {
    std::vector<Move> moves;
    for (int r = 0; r < 8; ++r) {
        for (int col = 0; col < 8; ++col) {
            if (colorAt(r, col) != c) continue;
            PieceType t = pieceAt(r, col);
            Square from{r, col};
            auto add = [&](int nr, int nc, bool ep = false, bool castle = false) {
                if (!isInside({nr, nc})) return;
                Piece target = at({nr, nc});
                if (target.type != PieceType::Empty && target.color == c) return;
                Move m; m.from = from; m.to = {nr, nc}; m.enPassant = ep; m.castle = castle;
                if (t == PieceType::Pawn && (nr == 0 || nr == 7)) m.promotion = PieceType::Queen;
                moves.push_back(m);
            };
            switch (t) {
                case PieceType::Pawn: {
                    int dir = (c == Side::White) ? -1 : 1;
                    int startRow = (c == Side::White) ? 6 : 1;
                    int nr = r + dir;
                    if (isInside({nr, col}) && pieceAt(nr, col) == PieceType::Empty) {
                        add(nr, col);
                        if (r == startRow && pieceAt(r + 2*dir, col) == PieceType::Empty)
                            add(r + 2*dir, col);
                    }
                    for (int dc : {-1, 1}) {
                        int nc = col + dc;
                        if (!isInside({nr, nc})) continue;
                        Piece target = at({nr, nc});
                        if (target.type != PieceType::Empty && target.color != c)
                            add(nr, nc);
                        else if (hasEnPassant_ && nr == enPassantTarget_.row && nc == enPassantTarget_.col)
                            add(nr, nc, true);
                    }
                    break;
                }
                case PieceType::Knight:
                    for (auto& d : KNIGHT_DELTAS) add(r + d[0], col + d[1]);
                    break;
                case PieceType::Bishop:
                    for (auto& d : BISHOP_DIRS) {
                        int nr = r + d[0], nc = col + d[1];
                        while (isInside({nr, nc})) {
                            add(nr, nc);
                            if (pieceAt(nr, nc) != PieceType::Empty) break;
                            nr += d[0]; nc += d[1];
                        }
                    }
                    break;
                case PieceType::Rook:
                    for (auto& d : ROOK_DIRS) {
                        int nr = r + d[0], nc = col + d[1];
                        while (isInside({nr, nc})) {
                            add(nr, nc);
                            if (pieceAt(nr, nc) != PieceType::Empty) break;
                            nr += d[0]; nc += d[1];
                        }
                    }
                    break;
                case PieceType::Queen:
                    for (auto& d : BISHOP_DIRS) {
                        int nr = r + d[0], nc = col + d[1];
                        while (isInside({nr, nc})) {
                            add(nr, nc);
                            if (pieceAt(nr, nc) != PieceType::Empty) break;
                            nr += d[0]; nc += d[1];
                        }
                    }
                    for (auto& d : ROOK_DIRS) {
                        int nr = r + d[0], nc = col + d[1];
                        while (isInside({nr, nc})) {
                            add(nr, nc);
                            if (pieceAt(nr, nc) != PieceType::Empty) break;
                            nr += d[0]; nc += d[1];
                        }
                    }
                    break;
                case PieceType::King: {
                    for (auto& d : KING_DIRS) add(r + d[0], col + d[1]);
                    // Castling
                    Side enemy = (c == Side::White) ? Side::Black : Side::White;
                    if (r == (c == Side::White ? 7 : 0) && col == 4 && !isSquareAttacked({r,4}, enemy)) {
                        bool canK = (c == Side::White) ? wK_ : bK_;
                        bool canQ = (c == Side::White) ? wQ_ : bQ_;
                        if (canK && pieceAt(r,5)==PieceType::Empty && pieceAt(r,6)==PieceType::Empty
                            && !isSquareAttacked({r,5}, enemy) && !isSquareAttacked({r,6}, enemy))
                            add(r, 6, false, true);
                        if (canQ && pieceAt(r,3)==PieceType::Empty && pieceAt(r,2)==PieceType::Empty && pieceAt(r,1)==PieceType::Empty
                            && !isSquareAttacked({r,3}, enemy) && !isSquareAttacked({r,2}, enemy))
                            add(r, 2, false, true);
                    }
                    break;
                }
                default: break;
            }
        }
    }
    return moves;
}

void ChessBoard::makeMoveUnchecked(const Move& m) {
    Piece moving = at(m.from);
    Piece captured = at(m.to);
    (void)captured;

    setPiece(m.from.row, m.from.col, Piece{PieceType::Empty, moving.color});
    setPiece(m.to.row, m.to.col, moving);

    if (moving.type == PieceType::Pawn) {
        if (m.enPassant) {
            int capRow = (moving.color == Side::White) ? m.to.row + 1 : m.to.row - 1;
            setPiece(capRow, m.to.col, Piece{PieceType::Empty, moving.color});
        }
        if (m.promotion != PieceType::Empty && (m.to.row == 0 || m.to.row == 7))
            setPiece(m.to.row, m.to.col, Piece{m.promotion, moving.color});
    }
    if (m.castle) {
        int row = m.from.row;
        if (m.to.col == 6) {  // king-side
            setPiece(row, 5, at({row, 7}));
            setPiece(row, 7, Piece{PieceType::Empty, moving.color});
        } else {  // queen-side
            setPiece(row, 3, at({row, 0}));
            setPiece(row, 0, Piece{PieceType::Empty, moving.color});
        }
    }

    // Update castling rights
    if (moving.type == PieceType::King) {
        if (moving.color == Side::White) wK_ = wQ_ = false;
        else bK_ = bQ_ = false;
    }
    if (moving.type == PieceType::Rook) {
        if (moving.color == Side::White) {
            if (m.from.col == 0) wQ_ = false;
            if (m.from.col == 7) wK_ = false;
        } else {
            if (m.from.col == 0) bQ_ = false;
            if (m.from.col == 7) bK_ = false;
        }
    }
    // Rook captured
    if (captured.type == PieceType::Rook) {
        if (m.to.row == 0 && m.to.col == 0) bQ_ = false;
        if (m.to.row == 0 && m.to.col == 7) bK_ = false;
        if (m.to.row == 7 && m.to.col == 0) wQ_ = false;
        if (m.to.row == 7 && m.to.col == 7) wK_ = false;
    }

    // En passant target
    hasEnPassant_ = false;
    enPassantTarget_ = {-1, -1};
    if (moving.type == PieceType::Pawn && std::abs(m.to.row - m.from.row) == 2) {
        hasEnPassant_ = true;
        enPassantTarget_ = {(m.to.row + m.from.row) / 2, m.from.col};
    }

    // Fifty-move clock: reset on pawn move or capture, else increment.
    if (moving.type == PieceType::Pawn || captured.type != PieceType::Empty || m.enPassant)
        halfmoveClock_ = 0;
    else
        ++halfmoveClock_;

    last_ = m;
    hasLast_ = true;
    side_ = (moving.color == Side::White) ? Side::Black : Side::White;
}

bool ChessBoard::inCheckAfterMake(const Move& m, Side c) const {
    ChessBoard copy = *this;
    copy.makeMoveUnchecked(m);
    return copy.isCheck(c);
}

std::vector<Move> ChessBoard::legalMovesForColor(Side c) const {
    std::vector<Move> result;
    for (auto& m : pseudoMoves(c)) {
        if (!inCheckAfterMake(m, c)) result.push_back(m);
    }
    return result;
}

std::vector<Move> ChessBoard::legalMoves() const { return legalMovesForColor(side_); }

void ChessBoard::makeMove(const Move& m) {
    // Only apply if it's in the legal list (caller should check).
    makeMoveUnchecked(m);
}

bool ChessBoard::isCheckmate(Side c) const {
    if (!isCheck(c)) return false;
    return legalMovesForColor(c).empty();
}

bool ChessBoard::isStalemate(Side c) const {
    if (isCheck(c)) return false;
    return legalMovesForColor(c).empty();
}

std::string ChessBoard::fen() const {
    std::ostringstream os;
    for (int r = 0; r < 8; ++r) {
        int empty = 0;
        for (int c = 0; c < 8; ++c) {
            Piece p = at({r, c});
            if (p.type == PieceType::Empty) { ++empty; continue; }
            if (empty) { os << empty; empty = 0; }
            char ch = ' ';
            switch (p.type) {
                case PieceType::Pawn: ch = 'p'; break;
                case PieceType::Knight: ch = 'n'; break;
                case PieceType::Bishop: ch = 'b'; break;
                case PieceType::Rook: ch = 'r'; break;
                case PieceType::Queen: ch = 'q'; break;
                case PieceType::King: ch = 'k'; break;
                default: break;
            }
            if (p.color == Side::White) ch = std::toupper(ch);
            os << ch;
        }
        if (empty) os << empty;
        if (r < 7) os << '/';
    }
    os << (side_ == Side::White ? " w" : " b");
    return os.str();
}

bool ChessBoard::insufficientMaterial() const {
    // Dead position (FIDE 5.2.2): neither side can possibly mate.
    int bishopsW = 0, bishopsB = 0, knightsW = 0, knightsB = 0;
    int bishopSquareColorW = -1, bishopSquareColorB = -1;
    int total = 0;
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c) {
            Piece p = at({r, c});
            if (p.type == PieceType::Empty) continue;
            ++total;
            switch (p.type) {
                case PieceType::Bishop:
                    if (p.color == Side::White) { ++bishopsW; bishopSquareColorW = (r + c) & 1; }
                    else { ++bishopsB; bishopSquareColorB = (r + c) & 1; }
                    break;
                case PieceType::Knight:
                    if (p.color == Side::White) ++knightsW; else ++knightsB;
                    break;
                case PieceType::Pawn:
                case PieceType::Rook:
                case PieceType::Queen:
                    return false;  // mating material present
                default:
                    break;
            }
        }
    // Only kings.
    if (total == 2) return true;
    // King + single minor vs king.
    if (total == 3 && (bishopsW + bishopsB + knightsW + knightsB) == 1) return true;
    // King + bishop(s) all on same color vs king + bishop(s) all on same color:
    // no mate possible if every bishop sits on the same square color.
    if (knightsW == 0 && knightsB == 0 && bishopsW > 0 && bishopsB > 0) {
        if (bishopSquareColorW == bishopSquareColorB) {
            // All bishops (both sides) on one color -> dead.
            bool allSame = true;
            for (int r = 0; r < 8 && allSame; ++r)
                for (int c = 0; c < 8 && allSame; ++c) {
                    Piece p = at({r, c});
                    if (p.type == PieceType::Bishop && ((r + c) & 1) != bishopSquareColorW)
                        allSame = false;
                }
            if (allSame) return true;
        }
    }
    // Two knights vs king is NOT auto-draw (mate possible on a blunder).
    return false;
}

std::string ChessBoard::positionKey() const {
    // Board + side + castling rights + en passant (FIDE 9.2.3).
    std::ostringstream os;
    os << fen();  // includes board + side
    os << ' ';
    os << (wK_ ? 'K' : '-') << (wQ_ ? 'Q' : '-') << (bK_ ? 'k' : '-') << (bQ_ ? 'q' : '-');
    os << ' ';
    // FIDE 9.2.3.1: only an en passant capture that is actually legal now
    // makes two otherwise equal positions different.
    bool epLive = false;
    if (hasEnPassant_)
        for (const auto& m : legalMoves())
            if (m.enPassant) { epLive = true; break; }
    if (epLive)
        os << char('a' + enPassantTarget_.col) << (8 - enPassantTarget_.row);
    else
        os << '-';
    return os.str();
}

}  // namespace plusachess