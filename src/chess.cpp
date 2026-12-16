#include "chess.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <ctime>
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
    fullmoveNumber_ = 1;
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

Square ChessBoard::findKing(Side c) const {
    for (int r = 0; r < 8; ++r)
        for (int cc = 0; cc < 8; ++cc)
            if (pieceAt(r, cc) == PieceType::King && colorAt(r, cc) == c)
                return Square{r, cc};
    return Square{-1, -1};
}

bool ChessBoard::isCheck(Side c) const {
    Square king = findKing(c);
    if (king.row < 0) return false;
    Side enemy = (c == Side::White) ? Side::Black : Side::White;
    return isSquareAttacked(king, enemy);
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

    // Fullmove number increments after Black's move.
    if (moving.color == Side::Black) ++fullmoveNumber_;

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

std::string ChessBoard::fullFen() const {
    std::ostringstream os;
    os << fen();
    os << ' ';
    // Castling availability.
    std::string castle;
    if (wK_) castle += 'K';
    if (wQ_) castle += 'Q';
    if (bK_) castle += 'k';
    if (bQ_) castle += 'q';
    os << (castle.empty() ? "-" : castle);
    os << ' ';
    // En passant target square (always emitted when a double push just
    // happened; repetition identity filters illegal ep separately).
    if (hasEnPassant_)
        os << char('a' + enPassantTarget_.col) << char('8' - enPassantTarget_.row);
    else
        os << '-';
    os << ' ' << halfmoveClock_ << ' ' << fullmoveNumber_;
    return os.str();
}

namespace {

// Map an uppercase/lowercase FEN piece character to (type, color).
// Returns false for unknown characters.
bool parsePieceChar(char ch, PieceType& type, Side& color) {
    switch (ch) {
        case 'p': type = PieceType::Pawn;   color = Side::Black; return true;
        case 'n': type = PieceType::Knight; color = Side::Black; return true;
        case 'b': type = PieceType::Bishop; color = Side::Black; return true;
        case 'r': type = PieceType::Rook;   color = Side::Black; return true;
        case 'q': type = PieceType::Queen;  color = Side::Black; return true;
        case 'k': type = PieceType::King;   color = Side::Black; return true;
        case 'P': type = PieceType::Pawn;   color = Side::White; return true;
        case 'N': type = PieceType::Knight; color = Side::White; return true;
        case 'B': type = PieceType::Bishop; color = Side::White; return true;
        case 'R': type = PieceType::Rook;   color = Side::White; return true;
        case 'Q': type = PieceType::Queen;  color = Side::White; return true;
        case 'K': type = PieceType::King;   color = Side::White; return true;
        default: return false;
    }
}

// Parse a non-negative integer field; rejects empty/non-digit input.
bool parseCountField(const std::string& s, int& out) {
    if (s.empty()) return false;
    int v = 0;
    for (char ch : s) {
        if (ch < '0' || ch > '9') return false;
        v = v * 10 + (ch - '0');
        if (v > 100000) return false;  // guard against overflow
    }
    out = v;
    return true;
}

char promotionChar(PieceType t) {
    switch (t) {
        case PieceType::Queen:  return 'Q';
        case PieceType::Rook:   return 'R';
        case PieceType::Bishop: return 'B';
        case PieceType::Knight: return 'N';
        default: return 'Q';
    }
}

char pieceLetter(PieceType t) {
    switch (t) {
        case PieceType::Knight: return 'N';
        case PieceType::Bishop: return 'B';
        case PieceType::Rook:   return 'R';
        case PieceType::Queen:  return 'Q';
        case PieceType::King:   return 'K';
        default: return '?';
    }
}

bool sameSquare(const Square& a, const Square& b) { return a.row == b.row && a.col == b.col; }

}  // namespace

bool ChessBoard::setFen(const std::string& fen) {
    std::istringstream is(fen);
    std::vector<std::string> f;
    std::string tok;
    while (is >> tok) f.push_back(tok);
    if (f.size() < 4 || f.size() > 6) return false;

    // --- Field 1: piece placement -------------------------------------
    std::vector<std::string> ranks;
    {
        size_t start = 0;
        while (true) {
            size_t slash = f[0].find('/', start);
            ranks.push_back(f[0].substr(start, slash == std::string::npos ? std::string::npos : slash - start));
            if (slash == std::string::npos) break;
            start = slash + 1;
        }
    }
    if (ranks.size() != 8) return false;

    std::array<std::array<Piece, 8>, 8> nb{};
    for (auto& row : nb) row.fill(Piece{PieceType::Empty, Side::White});
    for (int r = 0; r < 8; ++r) {
        if (ranks[r].empty()) return false;
        int count = 0;
        for (char ch : ranks[r]) {
            if (ch >= '1' && ch <= '8') { count += ch - '0'; continue; }
            PieceType t;
            Side col;
            if (!parsePieceChar(ch, t, col)) return false;
            if (count >= 8) return false;  // more than 8 squares on a rank
            nb[r][count++] = Piece{t, col};
        }
        if (count != 8) return false;
    }

    // Exactly one king per color (a kingless or duplicated-king position is
    // invalid).
    {
        int wk = 0, bk = 0;
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 8; ++c) {
                if (nb[r][c].type != PieceType::King) continue;
                if (nb[r][c].color == Side::White) ++wk;
                else ++bk;
            }
        if (wk != 1 || bk != 1) return false;
    }

    // --- Field 2: side to move ----------------------------------------
    Side side;
    if (f[1] == "w" || f[1] == "W") side = Side::White;
    else if (f[1] == "b" || f[1] == "B") side = Side::Black;
    else return false;

    // --- Field 3: castling availability --------------------------------
    bool nwK = false, nwQ = false, nbK = false, nbQ = false;
    if (f[2] != "-") {
        for (char ch : f[2]) {
            if (ch == 'K') { if (nwK) return false; nwK = true; }
            else if (ch == 'Q') { if (nwQ) return false; nwQ = true; }
            else if (ch == 'k') { if (nbK) return false; nbK = true; }
            else if (ch == 'q') { if (nbQ) return false; nbQ = true; }
            else return false;
        }
    }

    // Castling rights must match the board: a right is only meaningful with
    // the king on its home square and the matching rook still in the corner.
    // (Otherwise a later castling move would relocate an empty square.)
    {
        auto isPieceAt = [&](int r, int c, PieceType t, Side col) {
            return nb[r][c].type == t && nb[r][c].color == col;
        };
        bool wkHome = isPieceAt(7, 4, PieceType::King, Side::White);
        bool bkHome = isPieceAt(0, 4, PieceType::King, Side::Black);
        if ((nwK || nwQ) && !wkHome) return false;
        if ((nbK || nbQ) && !bkHome) return false;
        if (nwK && !isPieceAt(7, 7, PieceType::Rook, Side::White)) return false;
        if (nwQ && !isPieceAt(7, 0, PieceType::Rook, Side::White)) return false;
        if (nbK && !isPieceAt(0, 7, PieceType::Rook, Side::Black)) return false;
        if (nbQ && !isPieceAt(0, 0, PieceType::Rook, Side::Black)) return false;
    }

    // --- Field 4: en passant target ------------------------------------
    bool hasEp = false;
    Square epTarget{-1, -1};
    if (f[3] != "-") {
        if (f[3].size() != 2) return false;
        char file = f[3][0], rank = f[3][1];
        if (file < 'a' || file > 'h' || rank < '1' || rank > '8') return false;
        hasEp = true;
        epTarget = {static_cast<int>('8' - rank), static_cast<int>(file - 'a')};
        // Geometric validity: White to move means Black just double-pushed,
        // so the target sits on rank 6 with a black pawn on rank 5; Black to
        // move mirrors this on ranks 3/4. The target square itself must be
        // empty.
        int wantRow = (side == Side::White) ? 2 : 5;   // rank 6 / rank 3
        int pawnRow = (side == Side::White) ? 3 : 4;   // rank 5 / rank 4
        Side pawnColor = (side == Side::White) ? Side::Black : Side::White;
        if (epTarget.row != wantRow) return false;
        if (nb[epTarget.row][epTarget.col].type != PieceType::Empty) return false;
        if (nb[pawnRow][epTarget.col].type != PieceType::Pawn ||
            nb[pawnRow][epTarget.col].color != pawnColor)
            return false;
    }

    // --- Fields 5/6: halfmove clock and fullmove number ----------------
    int halfmove = 0, fullmove = 1;
    if (f.size() > 4 && !parseCountField(f[4], halfmove)) return false;
    if (f.size() > 5) {
        if (!parseCountField(f[5], fullmove)) return false;
        if (fullmove < 1) return false;
    }

    // Everything validated: commit.
    board_ = nb;
    side_ = side;
    wK_ = nwK; wQ_ = nwQ; bK_ = nbK; bQ_ = nbQ;
    hasEnPassant_ = hasEp;
    enPassantTarget_ = epTarget;
    halfmoveClock_ = halfmove;
    fullmoveNumber_ = fullmove;
    hasLast_ = false;
    last_ = Move{};
    return true;
}

std::string ChessBoard::moveToSan(const Move& m) const {
    // Defensive: the no-legal-moves sentinel ({{-1,-1},{-1,-1}}) and other
    // out-of-range moves must never reach board indexing.
    if (!isInside(m.from) || !isInside(m.to)) return std::string();
    Piece moving = at(m.from);
    Side enemy = (moving.color == Side::White) ? Side::Black : Side::White;
    std::string san;

    if (m.castle) {
        san = (m.to.col == 6) ? "O-O" : "O-O-O";
    } else {
        if (moving.type != PieceType::Pawn && moving.type != PieceType::King) {
            san += pieceLetter(moving.type);
            // Disambiguate when another piece of the same type can also move
            // to the destination: prefer file, then rank, then both.
            std::vector<Move> rivals;
            for (const auto& o : legalMoves()) {
                if (o.from.row == m.from.row && o.from.col == m.from.col) continue;
                if (!sameSquare(o.to, m.to)) continue;
                if (pieceAt(o.from.row, o.from.col) != moving.type) continue;
                rivals.push_back(o);
            }
            if (!rivals.empty()) {
                bool sameFile = false, sameRank = false;
                for (const auto& o : rivals) {
                    if (o.from.col == m.from.col) sameFile = true;
                    if (o.from.row == m.from.row) sameRank = true;
                }
                if (!sameFile) san += char('a' + m.from.col);
                else if (!sameRank) san += char('8' - m.from.row);
                else {
                    san += char('a' + m.from.col);
                    san += char('8' - m.from.row);
                }
            }
        }
        bool capture = (at(m.to).type != PieceType::Empty) || m.enPassant;
        if (moving.type == PieceType::Pawn) {
            if (capture) {
                san += char('a' + m.from.col);
                san += 'x';
            }
        } else if (capture) {
            san += 'x';
        }
        san += char('a' + m.to.col);
        san += char('8' - m.to.row);
        if (m.promotion != PieceType::Empty) {
            san += '=';
            san += promotionChar(m.promotion);
        }
    }

    // Check / checkmate suffix.
    ChessBoard copy = *this;
    copy.makeMoveUnchecked(m);
    if (copy.isCheckmate(enemy)) san += '#';
    else if (copy.isCheck(enemy)) san += '+';
    return san;
}

namespace {

// Parse one square token ("e2") starting at position i in s.
bool parseSquareToken(const std::string& s, size_t i, Square& out) {
    if (i + 1 >= s.size()) return false;
    char file = s[i], rank = s[i + 1];
    if (file < 'a' || file > 'h' || rank < '1' || rank > '8') return false;
    out = {static_cast<int>('8' - rank), static_cast<int>(file - 'a')};
    return true;
}

// Score magnitude treated as +/- infinity by the minimax search (a mate sits
// beyond any real evaluation, so it always wins the comparison).
constexpr int kMateScore = 100000;

// Material + slight central preference, from White's point of view.
int evaluatePosition(const ChessBoard& b) {
    int score = 0;
    const int val[] = {0, 100, 320, 330, 500, 900, 20000};
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c) {
            Piece p = b.at({r, c});
            if (p.type == PieceType::Empty) continue;
            int v = val[static_cast<int>(p.type)];
            int centerDist = std::abs(r - 3.5) + std::abs(c - 3.5);
            v += static_cast<int>((7 - centerDist) * 2);
            score += (p.color == Side::White) ? v : -v;
        }
    return score;
}

// Minimax + alpha-beta. The maximizing/minimizing branch follows the side
// actually to move at this node (White maximizes White-favorable scores).
int minimax(const ChessBoard& b, int depth, int alpha, int beta) {
    if (depth == 0) return evaluatePosition(b);
    Side cur = b.sideToMove();
    std::vector<Move> moves = b.legalMoves();
    if (moves.empty()) {
        if (b.isCheck(cur)) return (cur == Side::White) ? -kMateScore : kMateScore;
        return 0;  // stalemate
    }
    if (cur == Side::White) {
        int best = -kMateScore;
        for (auto& m : moves) {
            ChessBoard c = b;
            c.makeMove(m);
            best = std::max(best, minimax(c, depth - 1, alpha, beta));
            alpha = std::max(alpha, best);
            if (beta <= alpha) break;
        }
        return best;
    } else {
        int best = kMateScore;
        for (auto& m : moves) {
            ChessBoard c = b;
            c.makeMove(m);
            best = std::min(best, minimax(c, depth - 1, alpha, beta));
            beta = std::min(beta, best);
            if (beta <= alpha) break;
        }
        return best;
    }
}

}  // namespace

bool ChessBoard::parseMove(const std::string& str, Move& out) const {
    Square from, to;
    if (str.size() == 4) {
        if (!parseSquareToken(str, 0, from) || !parseSquareToken(str, 2, to))
            return false;
    } else if (str.size() == 5 && str[2] == '-') {
        if (!parseSquareToken(str, 0, from) || !parseSquareToken(str, 3, to))
            return false;
    } else {
        return false;
    }
    for (auto& m : legalMoves())
        if (m.from == from && m.to == to) {
            out = m;
            return true;
        }
    return false;
}

Move ChessBoard::pickAiMove(Side side) const {
    auto moves = legalMoves();
    if (moves.empty()) return Move{{-1, -1}, {-1, -1}};
    Move best = moves[0];
    int bestScore = (side == Side::White) ? -kMateScore : kMateScore;
    for (auto& m : moves) {
        ChessBoard c = *this;
        c.makeMove(m);
        int s = minimax(c, 1, -kMateScore, kMateScore);
        if ((side == Side::White && s > bestScore) ||
            (side == Side::Black && s < bestScore)) {
            bestScore = s;
            best = m;
        }
    }
    return best;
}

std::string buildPgn(const std::vector<std::string>& sans,
                     const std::string& resultTag,
                     Side firstSide,
                     int firstFullmove,
                     const std::string& whiteName,
                     const std::string& blackName) {
    std::ostringstream os;
    std::time_t t = std::time(nullptr);
    std::tm* lt = std::localtime(&t);
    std::string date = "????";
    if (lt) {
        char buf[16];
        std::strftime(buf, sizeof(buf), "%Y.%m.%d", lt);
        date = buf;
    }
    os << "[Event \"PlusaChess game\"]\n"
       << "[Site \"Termux / Linux\"]\n"
       << "[Date \"" << date << "\"]\n"
       << "[Round \"-\"]\n"
       << "[White \"" << whiteName << "\"]\n"
       << "[Black \"" << blackName << "\"]\n"
       << "[Result \"" << resultTag << "\"]\n\n";
    // Movetext: standard PGN pairs a White move with Black's reply on one
    // numbered item ("1. e4 e5"). A Black move that starts a segment (a game
    // beginning with Black to move, loaded from a FEN) carries "N..." using
    // the position's fullmove number; the counter advances after Black.
    bool blackFirst = (firstSide == Side::Black);
    int num = firstFullmove < 1 ? 1 : firstFullmove;
    std::string movetext;
    for (size_t i = 0; i < sans.size(); ++i) {
        bool isBlackMove = (i % 2 == 0) == blackFirst;
        bool prevWasWhite = (i > 0) && ((((i - 1) % 2) == 0) != blackFirst);
        if (isBlackMove) {
            if (!prevWasWhite) movetext += std::to_string(num) + "... ";
            movetext += sans[i] + " ";
            ++num;
        } else {
            movetext += std::to_string(num) + ". " + sans[i] + " ";
        }
    }
    movetext += resultTag;
    // Simple word wrap at 76 columns.
    std::istringstream ms(movetext);
    std::string word;
    int col = 0;
    while (ms >> word) {
        int wlen = static_cast<int>(word.size());
        if (col == 0) {
            os << word;
            col = wlen;
        } else if (col + 1 + wlen <= 76) {
            os << ' ' << word;
            col += 1 + wlen;
        } else {
            os << '\n' << word;
            col = wlen;
        }
    }
    return os.str();
}

}  // namespace plusachess