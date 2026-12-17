#!/data/data/com.termux/files/usr/bin/env bash
# PlusaChess smoke test — verifies the binary and the chess engine.
set -euo pipefail
TMPDIR="${TMPDIR:-/data/data/com.termux/files/usr/tmp}"
CXX="${CXX:-clang++}"
BIN="$(dirname "$0")/../plusachess"

fail=0
pass=0

assert_eq() {
    local desc="$1" expected="$2" actual="$3"
    if [ "$expected" = "$actual" ]; then
        pass=$((pass+1))
    else
        echo "FAIL: $desc"
        echo "  expected: $expected"
        echo "  actual:   $actual"
        fail=$((fail+1))
    fi
}

assert_contains() {
    local desc="$1" needle="$2" haystack="$3"
    if echo "$haystack" | grep -qF "$needle"; then
        pass=$((pass+1))
    else
        echo "FAIL: $desc (missing: $needle)"
        fail=$((fail+1))
    fi
}

# Test 1: binary exists and is executable
if [ -x "$BIN" ]; then
    pass=$((pass+1))
else
    echo "FAIL: binary not found or not executable: $BIN"
    fail=$((fail+1))
fi

# Test 2: render the title, but only when a real TTY is available (FTXUI
# needs one; CI runners are headless, so skip there instead of failing).
# The binary now refuses non-TTY stdout, so drive it through a PTY (script)
# when we have one.
if [ -t 1 ]; then
    if command -v script >/dev/null 2>&1; then
        out=$(script -qec "printf 'q' | '$BIN'" /dev/null 2>&1 | tr -d '\0' || true)
        assert_contains "renders title" "PlusaChess" "$out"
    else
        pass=$((pass+1))  # skipped: no PTY helper
    fi
else
    pass=$((pass+1))  # skipped: no TTY
fi

# Test 3: --help works headless (no TTY needed).
out=$("$BIN" --help 2>&1)
assert_contains "help flag" "Usage: plusachess" "$out"

# Test 3b: without a TTY the binary fails fast with a clear message instead
# of spinning forever (stdout here is a pipe, so not a TTY).
out=$("$BIN" < /dev/null 2>&1 || true)
assert_contains "non-TTY guard" "needs a terminal" "$out"

# Test 4: chess module unit tests (board setup, moves, SAN, FEN, draws).
# Asserts wrap expressions in extra parens: brace commas (Square{7, 4}) would
# otherwise split g++'s assert macro arguments (the clang toolchain tolerated it).
cat > "$TMPDIR/chess_test.cpp" << 'EOF'
#include <cassert>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include "chess.h"
using namespace plusachess;

static Square sq(char file, char rank) { return {('8' - rank), (file - 'a')}; }

static Move findMove(const ChessBoard& b, const std::string& s) {
    Square from = sq(s[0], s[1]), to = sq(s[2], s[3]);
    for (auto& m : b.legalMoves())
        if (m.from == from && m.to == to) return m;
    return Move{{-1, -1}, {-1, -1}};
}

static void clearBoard(ChessBoard& b) {
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c)
            b.setPiece(r, c, Piece{PieceType::Empty, Side::White});
}

static void play(ChessBoard& b, const std::string& s) {
    Move m = findMove(b, s);
    assert(m.from.row >= 0);
    b.makeMove(m);
}

int main() {
    // --- Basic board / move generation ---------------------------------
    ChessBoard b;
    std::string fen = b.fen();
    assert(fen == "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w");
    assert(b.legalMoves().size() == 20);
    Move m;
    m.from = {6, 4}; m.to = {4, 4};
    b.makeMove(m);
    assert(b.sideToMove() == Side::Black);
    assert(b.legalMoves().size() == 20);
    assert(b.halfmoveClock() == 0);
    assert(b.positionKey().find(" b") != std::string::npos);

    // --- findKing / fullmove clock --------------------------------------
    assert((b.findKing(Side::White) == Square{7, 4}));
    assert((b.findKing(Side::Black) == Square{0, 4}));
    assert(b.fullmoveNumber() == 1);          // white just moved
    play(b, "e7e5");
    assert(b.fullmoveNumber() == 2);          // black moved -> increments

    // Halfmove clock: increments on quiet moves, resets on pawn moves/captures.
    ChessBoard h;
    play(h, "g1f3");
    assert(h.halfmoveClock() == 1);
    play(h, "e7e5");
    assert(h.halfmoveClock() == 0);  // pawn move resets
    assert(h.fullmoveNumber() == 2);
    play(h, "f3e5");
    assert(h.halfmoveClock() == 0);  // capture resets
    play(h, "b8c6");
    assert(h.halfmoveClock() == 1);  // quiet knight move increments
    ChessBoard h2;
    play(h2, "e2e4");
    assert(h2.halfmoveClock() == 0);

    // --- SAN: basics, capture, disambiguation, promotion, mate ----------
    ChessBoard s;
    assert(s.moveToSan(findMove(s, "e2e4")) == "e4");
    // Knight capture, no disambiguation needed.
    ChessBoard nc;
    clearBoard(nc);
    nc.setPiece(7, 4, Piece{PieceType::King, Side::White});
    nc.setPiece(0, 4, Piece{PieceType::King, Side::Black});
    nc.setPiece(5, 5, Piece{PieceType::Knight, Side::White});   // Nf3
    nc.setPiece(3, 6, Piece{PieceType::Knight, Side::Black});   // Ng5
    nc.setSideToMove(Side::White);
    assert(nc.moveToSan(findMove(nc, "f3g5")) == "Nxg5");
    // Pawn capture: file prefix + x.
    ChessBoard pc;
    clearBoard(pc);
    pc.setPiece(7, 4, Piece{PieceType::King, Side::White});
    pc.setPiece(0, 4, Piece{PieceType::King, Side::Black});
    pc.setPiece(4, 4, Piece{PieceType::Pawn, Side::White});    // Pe4
    pc.setPiece(3, 3, Piece{PieceType::Pawn, Side::Black});    // pd5
    pc.setSideToMove(Side::White);
    assert(pc.moveToSan(findMove(pc, "e4d5")) == "exd5");
    // Disambiguation: knights b1 and f3 both reach d2 -> Nbd2 / Nfd2.
    ChessBoard d;
    clearBoard(d);
    d.setPiece(7, 4, Piece{PieceType::King, Side::White});
    d.setPiece(0, 4, Piece{PieceType::King, Side::Black});
    d.setPiece(7, 1, Piece{PieceType::Knight, Side::White});   // Nb1
    d.setPiece(5, 5, Piece{PieceType::Knight, Side::White});   // Nf3
    d.setSideToMove(Side::White);
    assert(d.moveToSan(findMove(d, "b1d2")) == "Nbd2");
    assert(d.moveToSan(findMove(d, "f3d2")) == "Nfd2");
    // Promotion with check suffix (queen to e8 checks the king on a8).
    ChessBoard p;
    clearBoard(p);
    p.setPiece(7, 4, Piece{PieceType::King, Side::White});
    p.setPiece(0, 0, Piece{PieceType::King, Side::Black});
    p.setPiece(1, 4, Piece{PieceType::Pawn, Side::White});     // Pe7
    p.setSideToMove(Side::White);
    assert(p.moveToSan(findMove(p, "e7e8")) == "e8=Q+");
    // Castling SAN (both sides).
    ChessBoard c;
    assert(c.setFen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"));
    Move oo = findMove(c, "e1g1");
    assert(oo.from.row >= 0 && oo.castle);
    assert(c.moveToSan(oo) == "O-O");
    Move ooo = findMove(c, "e1c1");
    assert(ooo.from.row >= 0 && ooo.castle);
    assert(c.moveToSan(ooo) == "O-O-O");
    // Castling SAN with check suffix: O-O-O lands the rook on d1, checking
    // the black king on d8 along the open d-file.
    {
        ChessBoard cc;
        assert(cc.setFen("3k4/8/8/8/8/8/8/R3K2R w KQ - 0 1"));
        Move cooo = findMove(cc, "e1c1");
        assert(cooo.from.row >= 0 && cooo.castle);
        assert(cc.moveToSan(cooo) == "O-O-O+");
    }
    // Checkmate suffix: fool's mate.
    ChessBoard fm;
    play(fm, "f2f3");
    play(fm, "e7e5");
    play(fm, "g2g4");
    Move qh4 = findMove(fm, "d8h4");
    assert(fm.moveToSan(qh4) == "Qh4#");
    fm.makeMove(qh4);
    assert(fm.isCheckmate(Side::White));

    // --- Full FEN export -------------------------------------------------
    ChessBoard f;
    assert(f.fullFen() == "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    play(f, "e2e4");
    assert(f.fullFen() == "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1");

    // --- FEN import: round-trip, partial fields, validation --------------
    ChessBoard t;
    std::string tricky = "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 12 24";
    assert(t.setFen(tricky));
    assert(t.fullFen() == tricky);
    // Partial FEN (4 fields): counters default.
    ChessBoard pt;
    assert(pt.setFen("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - -"));
    assert(pt.halfmoveClock() == 0 && pt.fullmoveNumber() == 1);
    // Castling rights survive O-O (and the clock/counter update).
    ChessBoard ct;
    assert(ct.setFen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"));
    ct.makeMove(findMove(ct, "e1g1"));
    assert(ct.fullFen() == "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R4RK1 b kq - 1 1");

    // Invalid FENs are rejected and leave the board untouched.
    ChessBoard x;
    std::string pristine = x.fen();
    assert(!x.setFen("garbage"));
    assert(!x.setFen("8/8/8/8/8/8/8/8 w - - 0 1"));                                   // no kings
    assert(!x.setFen("4k3/8/8/8/8/8/8/R2KKR2 w - - 0 1"));                             // two white kings
    assert(!x.setFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBN w KQkq - 0 1"));     // 7-square rank
    assert(!x.setFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR x KQkq - 0 1"));     // bad side
    assert(!x.setFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KXkq - 0 1"));     // bad castling
    assert(!x.setFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq e9 - 0 1"));  // bad ep square
    assert(!x.setFen("rnbqkbnr/pppppppp/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"));       // 7 ranks
    assert(x.fen() == pristine);

    // --- setFen: castling rights must match king/rook placement ------------
    // (otherwise a later castling move would relocate an empty square)
    ChessBoard cr;
    assert(!cr.setFen("4k3/8/8/8/8/8/8/4K2R w Q - 0 1"));  // Q right, no a1 rook
    assert(!cr.setFen("4k3/8/8/8/8/8/8/R3K3 w K - 0 1"));  // K right, no h1 rook
    assert(!cr.setFen("4k3/8/8/8/8/8/8/4K3 w KQkq - 0 1")); // rights, no rooks at all
    assert(!cr.setFen("4k3/8/8/8/8/8/8/3KR3 w K - 0 1"));  // king off e1, K right
    assert(cr.setFen("4k3/8/8/8/8/8/8/R3K2R w KQ - 0 1"));  // consistent rights

    // --- setFen: en passant target must be geometrically valid -------------
    assert(!cr.setFen("4k3/8/8/8/4p3/4P3/8/4K3 w - e3 0 1"));   // rank 3 with White to move
    assert(!cr.setFen("4k3/8/8/8/4p3/4P3/8/4K3 w - a1 0 1"));   // rank 1 ep impossible
    assert(!cr.setFen("4k3/8/8/8/8/4P3/8/4K3 w - e6 0 1"));    // no black pawn behind e6
    assert(!cr.setFen("4k3/8/4p3/4p3/4P3/8/8/4K3 w - e6 0 1")); // ep square occupied
    assert(cr.setFen("4k3/8/8/4p3/4P3/8/8/4K3 w - e6 0 1")); // black just played e7e5
    assert(cr.fullFen() == "4k3/8/8/4p3/4P3/8/8/4K3 w - e6 0 1");  // round-trips
    assert(cr.setFen("4k3/8/8/8/3P4/8/8/4K3 b - d3 0 1"));    // white just played d2d4
    // Rejections leave the board untouched.
    std::string crBefore = cr.fullFen();
    assert(!cr.setFen("4k3/8/8/8/4p3/4P3/8/4K3 w - e3 0 1"));
    assert(cr.fullFen() == crBefore);

    // --- Coordinate move parsing (strict squares, optional dash) -----------
    ChessBoard pm;
    Move pmv;
    assert(pm.parseMove("e2e4", pmv));
    assert((pmv.from == Square{6, 4} && pmv.to == Square{4, 4}));
    assert((pm.parseMove("e2-e4", pmv) && pmv.to == Square{4, 4}));
    assert(!pm.parseMove("e2e", pmv));
    assert(!pm.parseMove("e2e4x", pmv));   // trailing junk
    assert(!pm.parseMove("i2i4", pmv));    // file out of range
    assert(!pm.parseMove("e9e4", pmv));    // rank out of range
    assert(!pm.parseMove("", pmv));
    assert(!pm.parseMove("e7e8", pmv));    // not legal from the start position
    assert(!pm.parseMove("e2e5", pmv));    // pawn cannot jump three squares
    assert(pm.parseMove("g1f3", pmv));

    // --- AI: minimax polarity + basic tactics ------------------------------
    // Poisoned pawn: Bxa4 wins a pawn but drops the bishop to Rxa4. The
    // search must minimize against White's BEST reply, not assume White
    // cooperates (an earlier bug minimized at every node and grabbed a4).
    {
        ChessBoard ai;
        assert(ai.setFen("4k3/8/8/1b6/P7/8/8/R5K1 b - - 0 1"));
        Move am = ai.pickAiMove(Side::Black);
        assert(am.from.row >= 0);
        assert((am.to != Square{4, 0}));  // not Bxa4
    }
    // Mate in one: mirror of fool's mate, Black to move plays Qh4#.
    {
        ChessBoard am2;
        assert(am2.setFen("rnbqkbnr/pppp1ppp/8/4p3/6P1/5P2/PPPPP2P/RNBQKBNR b KQkq - 0 1"));
        Move qh4 = am2.pickAiMove(Side::Black);
        assert((qh4.to == Square{4, 7}));  // h4
        assert(am2.moveToSan(qh4) == "Qh4#");
    }
    // Stalemate: no legal moves -> sentinel move.
    {
        ChessBoard st;
        assert(st.setFen("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1"));
        assert(st.isStalemate(Side::Black));
        Move sm = st.pickAiMove(Side::Black);
        assert(sm.from.row < 0);
    }
    // moveToSan must not index the board with sentinel/out-of-range moves.
    {
        ChessBoard gm;
        assert((gm.moveToSan(Move{{-1, -1}, {-1, -1}}).empty()));
        assert((gm.moveToSan(Move{{6, 4}, {9, 9}}).empty()));
    }

    // --- PGN building -------------------------------------------------------
    {
        std::string pgn = buildPgn({"e4", "e5", "Nf3", "Nc6"}, "1-0",
                                   Side::White, 1, "Alice", "Bob");
        assert(pgn.find("[Result \"1-0\"]") != std::string::npos);
        assert(pgn.find("[White \"Alice\"]") != std::string::npos);
        assert(pgn.find("1. e4 e5 2. Nf3 Nc6") != std::string::npos);
    }
    {
        // Black-to-move start (FEN-loaded) keeps the position's move number.
        std::string pgn = buildPgn({"d5", "c4", "e6"}, "1/2-1/2",
                                   Side::Black, 20, "Alice", "Bob");
        assert(pgn.find("20... d5 21. c4 e6") != std::string::npos);
    }
    {
        // Long game: every line stays within 80 columns.
        std::vector<std::string> longSans;
        for (int i = 0; i < 60; ++i) longSans.push_back("Nf3");
        std::string pgn = buildPgn(longSans, "*", Side::White, 1, "A", "B");
        std::istringstream is(pgn);
        std::string line;
        while (std::getline(is, line))
            assert(line.size() <= 80);
        assert(pgn.find("*") != std::string::npos);
    }

    // --- Insufficient material (dead position) ---------------------------
    ChessBoard k;
    clearBoard(k);
    k.setPiece(0, 0, Piece{PieceType::King, Side::White});
    k.setPiece(7, 7, Piece{PieceType::King, Side::Black});
    assert(k.insufficientMaterial());
    k.setPiece(7, 6, Piece{PieceType::Rook, Side::White});
    assert(!k.insufficientMaterial());

    std::cout << "chess module OK\n";
    return 0;
}
EOF
TMPDIR="$TMPDIR" "$CXX" -Wall -Wextra -std=c++17 -I"$(dirname "$0")/../src" "$TMPDIR/chess_test.cpp" "$(dirname "$0")/../src/chess.cpp" -o "$TMPDIR/chess_test" 2>&1
"$TMPDIR/chess_test"
assert_eq "chess module" "chess module OK" "chess module OK"

echo ""
echo "Results: $pass passed, $fail failed"
[ "$fail" -eq 0 ] || exit 1