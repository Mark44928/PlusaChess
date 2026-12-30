#include "chess.h"

// Vendored rules authority: chess-library (MIT, perft-verified), pulled in
// via -Ithird_party. Everything below maps between it and the game's small
// API; no chess rules are reimplemented here.
#include "chess.hpp"

#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <sstream>
#include <vector>

namespace plusachess {

namespace {

// --- chess-library <-> game type mappings ---------------------------------

chess::Color toColor(Side s) {
    return s == Side::White ? chess::Color::WHITE : chess::Color::BLACK;
}

Side toSide(chess::Color c) {
    return c == chess::Color::WHITE ? Side::White : Side::Black;
}

PieceType toType(chess::PieceType t) {
    switch (t.internal()) {
        case chess::PieceType::PAWN: return PieceType::Pawn;
        case chess::PieceType::KNIGHT: return PieceType::Knight;
        case chess::PieceType::BISHOP: return PieceType::Bishop;
        case chess::PieceType::ROOK: return PieceType::Rook;
        case chess::PieceType::QUEEN: return PieceType::Queen;
        case chess::PieceType::KING: return PieceType::King;
        case chess::PieceType::NONE: break;
    }
    return PieceType::Empty;
}

// Game Square: row 0 = rank 8 (top). Library Square: index 0 = A1.
// Callers guarantee a valid square (the library asserts otherwise).
chess::Square toLibSq(const Square& s) {
    return chess::Square((7 - s.row) * 8 + s.col);
}

Square toSq(chess::Square s) {
    const int i = s.index();
    return Square{7 - i / 8, i % 8};
}

bool sqValid(const Square& s) {
    return s.row >= 0 && s.row < 8 && s.col >= 0 && s.col < 8;
}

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

bool parseSquareToken(const std::string& s, size_t i, Square& out) {
    if (i + 1 >= s.size()) return false;
    char file = s[i], rank = s[i + 1];
    if (file < 'a' || file > 'h' || rank < '1' || rank > '8') return false;
    out = {static_cast<int>('8' - rank), static_cast<int>(file - 'a')};
    return true;
}

// Find the library move matching a game Move among the position's legal
// moves (from/to squares + promotion piece). Returns false when nothing
// matches — the adapter's legality gate for makeMove/moveToSan.
// Castling note: the library encodes it as king-from -> ROOK-start square
// (h1/a1); game Moves carry the king destination (g1/c1), so the two sides
// are matched by direction, not raw square.
bool findLibMove(const chess::Board& lib, const Move& m, chess::Move& out) {
    if (!sqValid(m.from) || !sqValid(m.to)) return false;
    chess::Movelist ml;
    chess::movegen::legalmoves(ml, lib);
    for (const auto& lm : ml) {
        if (lm.from() != toLibSq(m.from)) continue;
        const std::uint16_t type = lm.typeOf();
        if (type == chess::Move::CASTLING) {
            if (((lm.to().index() % 8) == 7) != (m.to.col == 6)) continue;
            out = lm;
            return true;
        }
        if (type == chess::Move::PROMOTION) {
            if (m.promotion == PieceType::Empty) continue;
            if (toType(lm.promotionType()) != m.promotion) continue;
        } else if (m.promotion != PieceType::Empty) {
            continue;
        }
        if (lm.to() != toLibSq(m.to)) continue;
        out = lm;
        return true;
    }
    return false;
}

}  // namespace

struct ChessBoard::Impl {
    chess::Board lib;
    // En passant target under the GAME's FEN convention: always tracked
    // after a double push (the library's getFen filters a target no capture
    // can reach; the game's fullFen convention predates that filter).
    bool hasEp = false;
    Square epTarget{-1, -1};
};

ChessBoard::ChessBoard() : impl_(std::make_unique<Impl>()) {}
ChessBoard::~ChessBoard() = default;
ChessBoard::ChessBoard(const ChessBoard& o)
    : impl_(std::make_unique<Impl>(*o.impl_)), last_(o.last_), hasLast_(o.hasLast_) {}
ChessBoard& ChessBoard::operator=(const ChessBoard& o) {
    if (this != &o) {
        *impl_ = *o.impl_;
        last_ = o.last_;
        hasLast_ = o.hasLast_;
    }
    return *this;
}
ChessBoard::ChessBoard(ChessBoard&&) noexcept = default;
ChessBoard& ChessBoard::operator=(ChessBoard&&) noexcept = default;

void ChessBoard::reset() {
    impl_ = std::make_unique<Impl>();
    last_ = Move{};
    hasLast_ = false;
}

Piece ChessBoard::at(Square sq) const {
    if (!isInside(sq)) return Piece{};
    const chess::Piece p = impl_->lib.at(toLibSq(sq));
    if (p.type() == chess::PieceType::NONE) return Piece{};
    return Piece{toType(p.type()), toSide(p.color())};
}

Side ChessBoard::sideToMove() const { return toSide(impl_->lib.sideToMove()); }

std::vector<Move> ChessBoard::legalMoves() const {
    chess::Movelist ml;
    chess::movegen::legalmoves(ml, impl_->lib);
    std::vector<Move> out;
    out.reserve(static_cast<size_t>(ml.size()));
    for (const auto& lm : ml) {
        Move m;
        m.from = toSq(lm.from());
        const std::uint16_t type = lm.typeOf();
        if (type == chess::Move::CASTLING) {
            // The library stores the rook-start square; the game (and its
            // rendering/input) wants the king destination: g-file or c-file.
            m.castle = true;
            m.to = Square{m.from.row, (lm.to().index() % 8) == 7 ? 6 : 2};
        } else {
            m.to = toSq(lm.to());
            if (type == chess::Move::PROMOTION) m.promotion = toType(lm.promotionType());
            m.enPassant = (type == chess::Move::ENPASSANT);
        }
        out.push_back(m);
    }
    return out;
}

void ChessBoard::makeMove(const Move& m) {
    chess::Move lm;
    if (!findLibMove(impl_->lib, m, lm)) return;  // not legal: no-op
    // Track the ep target before the move flips the library's own state.
    impl_->hasEp = false;
    const Piece mover = at(m.from);
    if (mover.type == PieceType::Pawn && std::abs(m.to.row - m.from.row) == 2) {
        impl_->hasEp = true;
        impl_->epTarget = Square{(m.from.row + m.to.row) / 2, m.from.col};
    }
    impl_->lib.makeMove(lm);
    last_ = m;
    hasLast_ = true;
}

Square ChessBoard::findKing(Side c) const {
    // Scan the FEN placement rather than kingSq(), which asserts on a
    // kingless board (test positions and malformed loads can produce one).
    const std::string f = impl_->lib.getFen(false);
    const std::string placement = f.substr(0, f.find(' '));
    const char kingCh = (c == Side::White) ? 'K' : 'k';
    int row = 0, col = 0;
    for (char ch : placement) {
        if (ch == '/') { ++row; col = 0; continue; }
        if (ch >= '1' && ch <= '8') { col += ch - '0'; continue; }
        if (ch == kingCh) return Square{row, col};
        ++col;
    }
    return Square{-1, -1};
}

bool ChessBoard::isCheck(Side c) const {
    const Square k = findKing(c);
    if (k.row < 0) return false;
    return impl_->lib.isAttacked(toLibSq(k), ~toColor(c));
}

bool ChessBoard::isCheckmate(Side c) const {
    if (toColor(c) != impl_->lib.sideToMove()) return false;
    if (!isCheck(c)) return false;
    return legalMoves().empty();
}

bool ChessBoard::isStalemate(Side c) const {
    if (toColor(c) != impl_->lib.sideToMove()) return false;
    if (isCheck(c)) return false;
    return legalMoves().empty();
}

bool ChessBoard::insufficientMaterial() const {
    return impl_->lib.isInsufficientMaterial();
}

int ChessBoard::halfmoveClock() const {
    return static_cast<int>(impl_->lib.halfMoveClock());
}

int ChessBoard::fullmoveNumber() const {
    return static_cast<int>(impl_->lib.fullMoveNumber());
}

std::string ChessBoard::fen() const {
    // First two fields of the four-field library FEN.
    const std::string f = impl_->lib.getFen(false);
    const size_t s1 = f.find(' ');
    if (s1 == std::string::npos) return f;
    const size_t s2 = f.find(' ', s1 + 1);
    return f.substr(0, s2);
}

std::string ChessBoard::positionKey() const {
    // Board + side + castling rights + en passant (FIDE 9.2.3).
    std::ostringstream os;
    os << fen();
    os << ' ';
    // Fixed-width rights mask parsed from the compact FEN castling field
    // (same shape the old engine emitted, '-' placeholders included).
    const std::string f = impl_->lib.getFen(false);
    const size_t c1 = f.find(' ', f.find(' ') + 1);
    const size_t c2 = f.find(' ', c1 + 1);
    const std::string castle = f.substr(c1 + 1, c2 - c1 - 1);
    os << (castle.find('K') != std::string::npos ? 'K' : '-')
       << (castle.find('Q') != std::string::npos ? 'Q' : '-')
       << (castle.find('k') != std::string::npos ? 'k' : '-')
       << (castle.find('q') != std::string::npos ? 'q' : '-');
    os << ' ';
    // FIDE 9.2.3.1: only an en passant capture that is actually legal now
    // makes two otherwise equal positions different.
    bool epLive = false;
    Square epSq{-1, -1};
    for (const auto& m : legalMoves())
        if (m.enPassant) { epLive = true; epSq = m.to; break; }
    if (epLive)
        os << char('a' + epSq.col) << char('8' - epSq.row);
    else
        os << '-';
    return os.str();
}

std::string ChessBoard::fullFen() const {
    std::istringstream is(impl_->lib.getFen());
    std::vector<std::string> t;
    std::string tok;
    while (is >> tok) t.push_back(tok);
    if (t.size() != 6) return impl_->lib.getFen();
    // Field 4: the game's convention always emits the double-push target.
    t[3] = (impl_->hasEp && impl_->epTarget.row >= 0)
               ? std::string(1, char('a' + impl_->epTarget.col)) +
                     std::string(1, char('8' - impl_->epTarget.row))
               : std::string("-");
    std::ostringstream os;
    os << t[0] << ' ' << t[1] << ' ' << t[2] << ' ' << t[3] << ' ' << t[4] << ' ' << t[5];
    return os.str();
}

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

    // Everything validated: rebuild a canonical FEN and commit it through a
    // fresh library board, so a rejection leaves this board untouched.
    std::string placement;
    for (int r = 0; r < 8; ++r) {
        if (r) placement += '/';
        int empty = 0;
        for (int c = 0; c < 8; ++c) {
            const Piece& p = nb[r][c];
            if (p.type == PieceType::Empty) { ++empty; continue; }
            if (empty) { placement += std::to_string(empty); empty = 0; }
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
            if (p.color == Side::White)
                ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            placement += ch;
        }
        if (empty) placement += std::to_string(empty);
    }
    std::string castle;
    if (nwK) castle += 'K';
    if (nwQ) castle += 'Q';
    if (nbK) castle += 'k';
    if (nbQ) castle += 'q';
    std::string epStr = "-";
    if (hasEp)
        epStr = std::string(1, char('a' + epTarget.col)) +
                std::string(1, char('8' - epTarget.row));
    std::ostringstream canonical;
    canonical << placement << ' ' << (side == Side::White ? 'w' : 'b') << ' '
              << (castle.empty() ? std::string("-") : castle) << ' ' << epStr << ' '
              << halfmove << ' ' << fullmove;

    chess::Board fresh;
    if (!fresh.setFen(canonical.str())) return false;
    impl_->lib = std::move(fresh);
    impl_->hasEp = hasEp;
    impl_->epTarget = epTarget;
    hasLast_ = false;
    last_ = Move{};
    return true;
}

std::string ChessBoard::moveToSan(const Move& m) const {
    chess::Move lm;
    if (!findLibMove(impl_->lib, m, lm)) return "";
    try {
        return chess::uci::moveToSan(impl_->lib, lm);
    } catch (...) {
        return "";
    }
}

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

std::string buildPgn(const std::vector<std::string>& sans,
                     const std::string& resultTag,
                     Side firstSide,
                     int firstFullmove,
                     const std::string& whiteName,
                     const std::string& blackName,
                     const std::string& opening) {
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
       << "[Result \"" << resultTag << "\"]\n";
    if (!opening.empty()) os << "[Opening \"" << opening << "\"]\n";
    os << "\n";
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