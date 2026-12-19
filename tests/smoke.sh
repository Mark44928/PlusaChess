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
#include <cstdint>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include "analysis.h"
#include "bots.h"
#include "chess.h"
#include "llm.h"
#include "uci.h"
using namespace plusachess;
using namespace plusachess::llm;

static Square sq(char file, char rank) { return {('8' - rank), (file - 'a')}; }

// Bot roster sanity: eight named opponents, unique names, Elo ladder, the
// random bot engine-free and Nox maximum strength.
static void checkBots() {
    assert(kBotCount == 8);
    std::string names[kBotCount];
    for (int i = 0; i < kBotCount; ++i) names[i] = botAt(i).name;
    for (int i = 0; i < kBotCount; ++i)
        for (int j = i + 1; j < kBotCount; ++j)
            assert(names[i] != names[j]);
    for (int i = 0; i < kBotCount - 1; ++i) assert(botAt(i).elo < botAt(i + 1).elo);
    const Bot& fib = botAt(0);
    assert(fib.random && fib.elo == 0 && !fib.eloLimit && fib.threads == 1);
    assert(std::string(botEloText(fib)).find("Elo 0") == 0);
    assert(fib.intro && fib.reactionN == 3 && fib.ownN == 2 && fib.chatPct == 80 &&
           fib.winLine && fib.loseLine && fib.drawLine);
    const Bot& nox = botAt(kBotCount - 1);
    assert(nox.elo >= 3000 && nox.skill == 20 && !nox.eloLimit && nox.threads == 4 &&
           nox.hashMb == 64 && nox.moveTimeMs >= 2000);
    assert(std::string(botEloText(nox)) == "max");
    assert(nox.chatPct == 3 && nox.intro);
    const Bot& mastas = botAt(5);
    assert(mastas.eloLimit && mastas.elo == 1500);
    const Bot& hetras = botAt(6);
    assert(hetras.eloLimit && hetras.elo == 2000);
    assert(std::string(botEloText(hetras)) == "Elo 2000");
    assert(botAt(kBotCount).name == fib.name);  // wrap-around
}

static Move findMove(const ChessBoard& b, const std::string& s) {
    Square from = sq(s[0], s[1]), to = sq(s[2], s[3]);
    for (auto& m : b.legalMoves())
        if (m.from == from && m.to == to) return m;
    return Move{{-1, -1}, {-1, -1}};
}

static void play(ChessBoard& b, const std::string& s) {
    Move m = findMove(b, s);
    assert(m.from.row >= 0);
    b.makeMove(m);
}

int main(int, char** argv) {
    checkBots();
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
    assert(nc.setFen("4k3/8/8/6n1/8/5N2/8/4K3 w - - 0 1"));
    assert(nc.moveToSan(findMove(nc, "f3g5")) == "Nxg5");
    // Pawn capture: file prefix + x.
    ChessBoard pc;
    assert(pc.setFen("4k3/8/8/3p4/4P3/8/8/4K3 w - - 0 1"));
    assert(pc.moveToSan(findMove(pc, "e4d5")) == "exd5");
    // Disambiguation: knights b1 and f3 both reach d2 -> Nbd2 / Nfd2.
    ChessBoard d;
    assert(d.setFen("4k3/8/8/8/8/5N2/8/1N2K3 w - - 0 1"));
    assert(d.moveToSan(findMove(d, "b1d2")) == "Nbd2");
    assert(d.moveToSan(findMove(d, "f3d2")) == "Nfd2");
    // Promotion with check suffix (queen to e8 checks the king on a8). The
    // library generates queens first, so a pieceless "e7e8" resolves to the
    // queen promotion — the same first match the promotion picker refines.
    ChessBoard p;
    assert(p.setFen("k7/4P3/8/8/8/8/8/4K3 w - - 0 1"));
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

    // --- Endgame detection (rules; the AI opponent itself is the live
    // --- engine test below — there is no built-in engine anymore)
    // Mate-in-one position: Black to move has Qh4#.
    {
        ChessBoard am2;
        assert(am2.setFen("rnbqkbnr/pppp1ppp/8/4p3/6P1/5P2/PPPPP2P/RNBQKBNR b KQkq - 0 1"));
        Move qh4 = findMove(am2, "d8h4");
        assert((qh4.to == Square{4, 7}));  // h4
        assert(am2.moveToSan(qh4) == "Qh4#");
    }
    // Stalemate: no legal moves.
    {
        ChessBoard st;
        assert(st.setFen("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1"));
        assert(st.isStalemate(Side::Black));
        assert(st.legalMoves().empty());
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

    // --- perft through the adapter: the vendored library's rules, end to
    // --- end. Depth 3 from the start position = 8902 nodes (the number the
    // --- chess-library docs pin), which also pins the move-mapping layer.
    {
        std::function<std::uint64_t(ChessBoard&, int)> perft =
            [&](ChessBoard& b, int d) -> std::uint64_t {
                if (d == 0) return 1;
                std::vector<Move> moves = b.legalMoves();
                if (d == 1) return moves.size();
                std::uint64_t nodes = 0;
                for (const auto& m : moves) {
                    ChessBoard c = b;
                    c.makeMove(m);
                    nodes += perft(c, d - 1);
                }
                return nodes;
            };
        ChessBoard pb;
        assert(perft(pb, 1) == 20);
        assert(perft(pb, 2) == 400);
        assert(perft(pb, 3) == 8902);
    }

    // --- Insufficient material (dead position) ---------------------------
    ChessBoard k;
    assert(k.setFen("4k3/8/8/8/8/8/8/4K3 w - - 0 1"));
    assert(k.insufficientMaterial());
    ChessBoard kr;
    assert(kr.setFen("4k3/8/8/8/8/8/8/R3K2R w - - 0 1"));
    assert(!kr.insufficientMaterial());

    // --- UCI bridge: engine-output validation (trust boundary) -------------
    {
        ChessBoard u;
        std::vector<Move> lm = u.legalMoves();
        Move um;
        assert(matchUciMove("e2e4", lm, um));
        assert((um.from == Square{6, 4} && um.to == Square{4, 4}));
        assert(matchUciMove("g1f3", lm, um));
        assert(!matchUciMove("e7e8q", lm, um));  // not legal from start
        assert(!matchUciMove("e2e5", lm, um));   // illegal jump
        assert(!matchUciMove("e2e4x", lm, um));  // wrong length
        assert(!matchUciMove("i2i4", lm, um));   // bad file
        assert(!matchUciMove("", lm, um));
        assert(!matchUciMove("(none)", lm, um));
        // Promotion piece must match the engine's choice exactly. This
        // engine generates ONE promotion move per push (piece preset Queen),
        // so the UCI char overwrites it — underpromotion included.
        ChessBoard up;
        assert(up.setFen("4k3/P7/8/8/8/8/8/4K3 w - - 0 1"));
        std::vector<Move> upm = up.legalMoves();
        assert(matchUciMove("a7a8q", upm, um));
        assert(um.promotion == PieceType::Queen);
        assert(matchUciMove("a7a8n", upm, um));
        assert(um.promotion == PieceType::Knight);
        assert(matchUciMove("a7a8r", upm, um));
        assert(um.promotion == PieceType::Rook);
        assert(!matchUciMove("a7a8", upm, um));   // promo char required
        assert(!matchUciMove("a7a8u", upm, um));  // bad promo char
        assert(!matchUciMove("e2e4q", lm, um));   // char on a quiet move
        // findStockfish: explicit env override (this very binary proves the
        // access() check); an empty PATH finds nothing.
        setenv("PLUSACHESS_STOCKFISH", argv[0], 1);
        assert(findStockfish() == argv[0]);
        unsetenv("PLUSACHESS_STOCKFISH");
        setenv("PATH", "/nonexistent-dir-xyz", 1);
        assert(findStockfish().empty());
    }

    // --- LLM bridge: JSON, free filter, move extraction (pure functions) ---
    {
        // Catalog sample: free via isFree, free via :free suffix, paid ones
        // excluded even at zero price; escaped names survive parsing.
        const Json cat = parseJson(
            "{\"data\":["
            "{\"id\":\"a/b:free\",\"name\":\"A \\\"q\\\" \\u00e9 \\ud83d\\ude00\"},"
            "{\"id\":\"c/d\",\"name\":\"C\",\"isFree\":true,\"pricing\":{\"prompt\":\"0\"}},"
            "{\"id\":\"e/f\",\"name\":\"E\",\"pricing\":{\"prompt\":\"0\",\"completion\":\"0\"}},"
            "{\"id\":\"g/h\",\"isFree\":false}"
            "]}");
        const auto models = parseFreeModels(cat);
        assert(models.size() == 2);
        assert(models[0].id == "a/b:free");
        assert(models[1].id == "c/d");
        // \u00e9 -> UTF-8 C3 A9; surrogate pair -> UTF-8 F0 9F 98 80.
        assert(models[0].name == "A \"q\" \xc3\xa9 \xf0\x9f\x98\x80");
        // Malformed input parses to Null — remote bytes never crash us.
        assert(parseJson("{\"data\":").type == Json::Type::Null);
        assert(parseJson("").type == Json::Type::Null);
        const Json nums = parseJson("{\"n\":-3.5e2,\"b\":true,\"z\":null}");
        assert(nums.find("n")->number == -350.0);
        assert(nums.find("b")->boolean);
        assert(nums.find("z")->type == Json::Type::Null);
        assert(nums.find("missing") == nullptr);
        // jsonString round-trips through the parser.
        const std::string weird = "he said \"hi\"\n\t\x01ok";
        assert(parseJson(jsonString(weird)).string == weird);
        // Gateway error envelopes become status-line messages.
        assert(gatewayErrorMessage(parseJson("{\"error\":{\"message\":\"boom\",\"code\":400}}"))
               == "boom [HTTP 400]");
        assert(gatewayErrorMessage(parseJson("{\"error\":{\"code\":\"PAID_MODEL_AUTH_REQUIRED\"}}"))
               == "HTTP PAID_MODEL_AUTH_REQUIRED");
        assert(gatewayErrorMessage(parseJson("{\"data\":[]}")).empty());
        // Move extraction from untrusted prose.
        ChessBoard lb;
        const auto lmv = lb.legalMoves();
        Move lm;
        assert(extractUciMove("e2e4", lmv, lm));
        assert(extractUciMove("I will play e2e4. Great?", lmv, lm));
        assert(extractUciMove("**e2e4**", lmv, lm));
        assert(extractUciMove("e2-e4", lmv, lm));
        assert(extractUciMove("E2E4", lmv, lm));
        assert((lm.to == Square{4, 4}));
        assert(!extractUciMove("e2e5", lmv, lm));  // illegal
        assert(!extractUciMove("Qh4#", lmv, lm));  // SAN, not coordinates
        assert(!extractUciMove("", lmv, lm));
        // Promotion demands an explicit piece char (strict like bestmove).
        ChessBoard lp;
        assert(lp.setFen("k7/4P3/8/8/8/8/8/4K3 w - - 0 1"));
        const auto lpm = lp.legalMoves();
        assert(extractUciMove("Underpromotion: e7e8n!", lpm, lm));
        assert(lm.promotion == PieceType::Knight);
        assert(extractUciMove("e7e8q", lpm, lm));
        assert(lm.promotion == PieceType::Queen);
        assert(!extractUciMove("e7e8", lpm, lm));  // no piece char
        // The prompt's legal list uses the same UCI shape matchUciMove eats.
        const std::string list = legalListUci(lmv);
        assert(list.find("e2e4") != std::string::npos);
        assert(list.find("g1f3") != std::string::npos);
        assert(legalListUci(lpm).find("e7e8q") != std::string::npos);
        // Structured reply parsing: make_move tool call, then JSON content.
        const Json toolReply = parseJson(
            "{\"choices\":[{\"message\":{\"content\":null,\"tool_calls\":[{\"id\":\"c1\","
            "\"type\":\"function\",\"function\":{\"name\":\"make_move\","
            "\"arguments\":\"{\\\"move\\\": \\\"e7e5\\\"}\"}}]}}]}");
        assert(toolCallMove(toolReply) == "e7e5");
        // A hallucinated tool name is not the contract.
        const Json wrongTool = parseJson(
            "{\"choices\":[{\"message\":{\"tool_calls\":[{\"function\":{\"name\":\"eat_pawn\","
            "\"arguments\":\"{\\\"move\\\": \\\"e7e5\\\"}\"}}]}}]}");
        assert(toolCallMove(wrongTool).empty());
        // Non-standard providers: arguments as an object instead of a string.
        const Json objArgs = parseJson(
            "{\"choices\":[{\"message\":{\"tool_calls\":[{\"function\":{\"name\":\"make_move\","
            "\"arguments\":{\"move\":\"g1f3\"}}}]}}]}");
        assert(toolCallMove(objArgs) == "g1f3");
        assert(toolCallMove(parseJson("{\"choices\":[]}")).empty());
        assert(toolCallMove(parseJson("garbage")).empty());
        assert(jsonContentMove("{\"move\": \"d8h4\"}") == "d8h4");
        assert(jsonContentMove("```json\n{\"move\":\"d8h4\"}\n```") == "d8h4");
        assert(jsonContentMove("sure! {\"move\": \"e2e4\"} hope that helps") == "e2e4");
        assert(jsonContentMove("plain e2e4").empty());
        assert(jsonContentMove("{\"nope\":1}").empty());
        // Reasoning-model replies: thinking lives in `reasoning`, only
        // tool_calls/content count; a length-truncated reasoner gets the
        // token-budget hint; the budget is big enough for real thinking
        // (600 used to starve every move on reasoners).
        assert(kChatMaxTokens >= 2048);
        {
            std::string cand, verr;
            const Json reasonTool = parseJson(
                "{\"choices\":[{\"finish_reason\":\"tool_calls\",\"message\":{"
                "\"content\":null,\"reasoning\":\"considering e4 and d4...\","
                "\"tool_calls\":[{\"type\":\"function\",\"function\":{\"name\":\"make_move\","
                "\"arguments\":\"{\\\"move\\\":\\\"e7e5\\\"}\"}}]}}]}");
            assert(moveCandidateFromReply(reasonTool, cand, verr));
            assert(cand == "e7e5");
            const Json reasonJson = parseJson(
                "{\"choices\":[{\"finish_reason\":\"stop\",\"message\":{"
                "\"content\":\"{\\\"move\\\": \\\"d7d5\\\"}\",\"reasoning\":\"...\"}}]}");
            assert(moveCandidateFromReply(reasonJson, cand, verr));
            assert(cand == "d7d5");
            const Json truncated = parseJson(
                "{\"choices\":[{\"finish_reason\":\"length\",\"message\":{"
                "\"content\":\"\",\"reasoning\":\"still thinking...\"}}]}");
            cand.clear(); verr.clear();
            assert(!moveCandidateFromReply(truncated, cand, verr));
            assert(verr.find("token limit") != std::string::npos);
            const Json refused = parseJson(
                "{\"choices\":[{\"finish_reason\":\"stop\",\"message\":{\"content\":null}}]}");
            assert(!moveCandidateFromReply(refused, cand, verr));
            assert(verr.find("empty reply") != std::string::npos);
            assert(!moveCandidateFromReply(parseJson(
                "{\"error\":{\"message\":\"boom\",\"code\":400}}"), cand, verr));
            assert(verr == "boom [HTTP 400]");
        }
        // Offline catalog cache round-trip (HOME redirected into $TMPDIR).
        unsetenv("XDG_CACHE_HOME");
        const std::string cacheHome =
            std::string(getenv("TMPDIR") ? getenv("TMPDIR") : ".") + "/pcs-cache-test";
        setenv("HOME", cacheHome.c_str(), 1);
        assert(saveCachedModels({{"a/b:free", "A"}, {"c/d", ""}}));
        const auto cachedBack = loadCachedModels();
        assert(cachedBack.size() == 2);
        assert(cachedBack[0].id == "a/b:free");
        assert(cachedBack[1].id == "c/d");
        // exportText writes into the cache dir (HOME redirected above);
        // without termux-api the file path is the honest answer.
        const std::string exp = exportText("last.test", "hello\nworld\n");
        assert(!exp.empty());
        if (exp.rfind("saved: ", 0) == 0) {
            std::ifstream f(exp.substr(7));
            std::string all, ln;
            while (std::getline(f, ln)) all += ln + "\n";
            assert(all == "hello\nworld\n");
        }
        // shortPath keeps status lines inside 80 columns ($HOME -> ~), and
        // saveExport splits the instant file write from the slow clipboard
        // step the TUI now runs on a worker thread.
        assert(shortPath(cacheHome + "/.cache/plusachess/last.pgn") ==
               "~/.cache/plusachess/last.pgn");
        assert(shortPath("/opt/elsewhere/x") == "/opt/elsewhere/x");
        std::string sp, se;
        assert(saveExport("split.test", "one\ntwo\n", sp, se));
        assert(sp == cacheDir() + "/split.test");
        {
            std::ifstream f(sp);
            std::string all, ln;
            while (std::getline(f, ln)) all += ln + "\n";
            assert(all == "one\ntwo\n");
        }
    }

    // --- Analysis core (pure math; published formulas pinned) -------------
    {
        using namespace plusachess::analysis;
        // Win%: equal = 50, monotone, clamped at ±1000cp.
        assert(std::abs(whiteWinPercent(Eval{0, 0, false, true}) - 50.0) < 1e-9);
        assert(whiteWinPercent(Eval{200, 0, false, true}) > whiteWinPercent(Eval{100, 0, false, true}));
        assert(whiteWinPercent(Eval{5000, 0, false, true}) <= 100.0);
        assert(whiteWinPercent(Eval{-5000, 0, false, true}) >= 0.0);
        // Mate scores are side-to-move relative (UCI spec); mate 0 with
        // isMate = the side to move is checkmated NOW.
        assert(whiteWinPercent(Eval{0, 3, true, true}) == 100.0);   // White mates in 3
        assert(whiteWinPercent(Eval{0, -2, true, true}) == 0.0);    // White gets mated in 2
        assert(whiteWinPercent(Eval{0, 3, true, false}) == 0.0);    // Black mates in 3
        assert(whiteWinPercent(Eval{0, -2, true, false}) == 100.0); // Black gets mated in 2
        assert(whiteWinPercent(Eval{0, 0, true, true}) == 0.0);     // White mated now
        assert(whiteWinPercent(Eval{0, 0, true, false}) == 100.0);  // Black mated now
        // Mover-relative flips.
        assert(moverWinPercent(Eval{0, 3, true, true}, true) == 100.0);
        assert(moverWinPercent(Eval{0, 3, true, false}, false) == 100.0);
        assert(moverWinPercent(Eval{200, 0, false, true}, false) < 50.0);
        // Expected points: mate = 1/0, even = 0.5.
        assert(expectedPoints(Eval{0, 0, true, true}, true) == 0.0);
        assert(expectedPoints(Eval{0, 0, true, false}, true) == 1.0);
        assert(expectedPoints(Eval{0, 4, true, true}, true) == 1.0);
        assert(std::abs(expectedPoints(Eval{0, 0, false, true}, true) - 0.5) < 1e-9);
        // Accuracy: no drop = 100, monotone in the drop, clamped to 0-100.
        assert(std::abs(moveAccuracy(50.0, 50.0) - 100.0) < 0.01);
        assert(moveAccuracy(80.0, 60.0) < moveAccuracy(80.0, 70.0));
        assert(moveAccuracy(100.0, 0.0) <= 100.0);
        assert(moveAccuracy(10.0, 90.0) >= 0.0);
        // Classification: the engine's best is never judged; EP-loss bands.
        const Eval evW{0, 0, false, true}, evB{0, 0, false, false};
        assert(classifyMove(true, 0.5, evW, evB) == Verdict::Best);
        assert(classifyMove(false, 0.01, evW, evB) == Verdict::Excellent);
        assert(classifyMove(false, 0.03, evW, evB) == Verdict::Good);
        assert(classifyMove(false, 0.07, evW, evB) == Verdict::Inaccuracy);
        assert(classifyMove(false, 0.15, evW, evB) == Verdict::Mistake);
        assert(classifyMove(false, 0.30, evW, evB) == Verdict::Blunder);
        // Zero/negative EP loss on a NON-top move is search noise: Excellent,
        // ★ stays reserved for the engine's actual choice.
        assert(classifyMove(false, -0.01, evW, evB) == Verdict::Excellent);
        assert(classifyMove(true, -0.5, evW, evB) == Verdict::Best);
        // Mate created against the mover (after: stm is the opponent and
        // mates — raw mate > 0): bands on the mover's own pre-move eval.
        assert(classifyMove(false, 0.0, Eval{-1200, 0, false, true}, Eval{0, 2, true, false}) == Verdict::Inaccuracy);
        assert(classifyMove(false, 0.0, Eval{-800, 0, false, true}, Eval{0, 2, true, false}) == Verdict::Mistake);
        assert(classifyMove(false, 0.0, Eval{20, 0, false, true}, Eval{0, 2, true, false}) == Verdict::Blunder);
        // Own mate thrown away (evaporated): bands on the mover's post eval
        // (after's stm is the opponent, so own = -after.cp).
        assert(classifyMove(false, 0.0, Eval{0, 4, true, true}, Eval{-1200, 0, false, false}) == Verdict::Inaccuracy);
        assert(classifyMove(false, 0.0, Eval{0, 4, true, true}, Eval{-800, 0, false, false}) == Verdict::Mistake);
        assert(classifyMove(false, 0.0, Eval{0, 4, true, true}, Eval{-50, 0, false, false}) == Verdict::Blunder);
        // Own mate realized differently: unflagged -> Good.
        assert(classifyMove(false, 0.0, Eval{0, 4, true, true}, Eval{0, -2, true, false}) == Verdict::Good);
        // Helpers.
        Move um;
        um.from = Square{6, 4};
        um.to = Square{4, 4};
        assert(uciString(um) == "e2e4");
        um.from = Square{1, 4};
        um.promotion = PieceType::Queen;
        um.to = Square{0, 4};
        assert(uciString(um) == "e7e8q");
        assert(evalToCp(Eval{50, 0, false, true}) == 50);
        assert(evalToCp(Eval{0, 3, true, true}) == 9970);
        assert(evalToCp(Eval{0, -3, true, true}) == -9970);
        assert(evalToCp(Eval{0, 3, true, false}) == -9970);  // Black mates in 3
        assert(evalToCp(Eval{0, 0, true, true}) == -10000);  // White mated now
        assert(evalToCp(Eval{0, 0, true, false}) == 10000);
        assert(winGlyph(0.0) == " ");
        assert(winGlyph(50.0) == "▄");
        assert(winGlyph(100.0) == "█");
        assert(phaseOfFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1") == 1);
        assert(phaseOfFen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 15") == 2);
        assert(phaseOfFen("4k3/8/8/8/8/8/8/4K3 w - - 1 40") == 3);
        // summarize aggregates per player and phase.
        std::vector<Ply> ps = {
            {"e4", "", Verdict::Best, 100.0, 0, 55.0, 55.0, true, 1, "+0.3", "1. "},
            {"e5", "", Verdict::Excellent, 95.0, 10, 45.0, 45.0, false, 1, "+0.2", "1... "},
            {"Nf3", "", Verdict::Blunder, 20.0, 300, 55.0, 25.0, true, 1, "+0.1", "2. "},
        };
        const Summary s = summarize(ps);
        assert(s.white.plies == 2 && s.black.plies == 1);
        assert(s.white.blunder == 1);
        assert(s.black.excellent == 1);
        assert(std::abs(s.white.accuracy() - 60.0) < 0.01);
        assert(s.white.acpl() == 150.0);
        assert(s.openW.plies == 2 && s.openB.plies == 1);
        assert(s.midW.plies == 0 && s.midW.accuracy() < 0.0);
        // coachLine: deterministic engine summary from the analysis data.
        const std::string cl = coachLine(s, ps);
        assert(cl.find("White blundered 2. Nf3") != std::string::npos);
        assert(cl.find("60% vs 95% accuracy") != std::string::npos);
        // Mistake (no blunder) wording + best-move hint.
        std::vector<Ply> mist = {
            {"g4", "Nc3", Verdict::Mistake, 30.0, 250, 55.0, 20.0, true, 1, "-1.0", "2. "},
        };
        const std::string ml = coachLine(summarize(mist), mist);
        assert(ml.find("White erred 2. g4 (best Nc3)") != std::string::npos);
        // Clean game: nothing below Good.
        std::vector<Ply> clean = {
            {"e4", "", Verdict::Best, 100.0, 0, 55.0, 55.0, true, 1, "+0.3", "1. "},
            {"e5", "", Verdict::Excellent, 100.0, 0, 45.0, 45.0, false, 1, "+0.2", "1... "},
        };
        assert(coachLine(summarize(clean), clean) == "100% vs 100% accuracy - clean game");
    }

    std::cout << "chess module OK\n";
    return 0;
}
EOF
# Test binaries live in an isolated dir so findStockfish()'s exe-relative
# bundled candidates can never accidentally hit a real engines/ tree.
TESTBIN="$TMPDIR/pcs-test/bin"
mkdir -p "$TESTBIN"
TMPDIR="$TMPDIR" "$CXX" -Wall -Wextra -std=c++17 -pthread \
    -I"$(dirname "$0")/../src" -I"$(dirname "$0")/../third_party" \
    "$TMPDIR/chess_test.cpp" "$(dirname "$0")/../src/chess.cpp" -o "$TESTBIN/chess_test" 2>&1
"$TESTBIN/chess_test"
assert_eq "chess module" "chess module OK" "chess module OK"

# Test 5: Stockfish UCI bridge — drives the real binary: handshake, a search
# from the start position, move validation, a second search from the resulting
# position, and clean shutdown. Every read in the bridge is deadline-bounded,
# so this cannot hang even against a wedged engine. Skipped (not failed) when
# no engine exists anywhere: $PLUSACHESS_STOCKFISH, PATH, or the repo-bundled
# engines/<platform>/ copy from 'make engine' (bare CI runners have none).
ENGINE=""
if [ -n "${PLUSACHESS_STOCKFISH:-}" ] && [ -x "${PLUSACHESS_STOCKFISH}" ]; then
    ENGINE="$PLUSACHESS_STOCKFISH"
elif command -v stockfish >/dev/null 2>&1; then
    ENGINE="$(command -v stockfish)"
else
    _m="$(uname -m)"; _a=0
    if [ -x /system/bin/sh ]; then _a=1; fi
    case "${PREFIX:-}" in */com.termux/*) _a=1 ;; esac
    _p=""
    case "$_m" in
        aarch64|arm64) if [ "$_a" = 1 ]; then _p=android-aarch64; else _p=linux-aarch64; fi ;;
        x86_64|amd64) _p=linux-x86_64 ;;
        armv7l|armv8l) if [ "$_a" = 1 ]; then _p=android-armv7l; fi ;;
    esac
    if [ -n "$_p" ] && [ -x "$(dirname "$0")/../engines/$_p/stockfish" ]; then
        ENGINE="$(cd "$(dirname "$0")/.." && pwd)/engines/$_p/stockfish"
    fi
fi
if [ -n "$ENGINE" ]; then
    cat > "$TMPDIR/uci_live_test.cpp" << 'EOF'
#include <cassert>
#include <chrono>
#include <iostream>
#include <string>
#include "uci.h"
using namespace plusachess;

int main() {
    std::string exe = findStockfish();
    assert(!exe.empty());
    Stockfish sf;
    assert(sf.start(exe));
    assert(sf.running());
    // Regression: newGame used to wait 5 s for a readyok that ucinewgame
    // never sends (it froze the UI on every vs-Stockfish start).
    const auto t0 = std::chrono::steady_clock::now();
    sf.newGame();
    const auto ngMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::steady_clock::now() - t0).count();
    assert(ngMs < 2500);
    // Difficulty option round-trip (Settings d sends Skill Level 0-20).
    assert(sf.setOption("Skill Level", "5"));
    assert(sf.setOption("Skill Level", "20"));
    ChessBoard b;
    Move m;
    std::string mv;
    assert(sf.think("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 200, mv));
    assert(matchUciMove(mv, b.legalMoves(), m));
    b.makeMove(m);
    // The engine keeps state across moves; the next search validates too.
    assert(sf.think(b.fullFen(), 200, mv));
    assert(matchUciMove(mv, b.legalMoves(), m));
    // Analysis search: start position, shallow — best move + a score.
    AnalyseResult ar;
    assert(sf.analyse("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 6, 2000, ar));
    assert(!ar.bestmove.empty());
    assert(ar.haveScore);
    assert(ar.depth >= 1);
    // Terminal position: mate now → valid result, no bestmove, mate 0.
    AnalyseResult tr;
    assert(sf.analyse("rnb1kbnr/pppp1ppp/8/4p3/6Pq/5P2/PPPPP2P/RNBQKBNR w KQkq - 0 3", 4, 1000, tr));
    assert(tr.bestmove.empty());
    assert(tr.isMate && tr.mate == 0);
    // Score perspective: White up a queen, Black to move → the side-to-move
    // relative cp must read clearly negative (KQvK at this depth sits around
    // -450..-550; a White-relative reading would be positive).
    AnalyseResult pr;
    assert(sf.analyse("4k3/8/8/8/8/8/8/4K1Q1 b - - 0 1", 6, 2000, pr));
    assert(pr.haveScore && !pr.isMate && pr.cp < -300);
    sf.stop();
    assert(!sf.running());
    assert(!sf.setOption("Skill Level", "5"));  // stopped engine refuses
    std::cout << "uci bridge OK\n";
    return 0;
}
EOF
    if TMPDIR="$TMPDIR" "$CXX" -Wall -Wextra -std=c++17 -pthread \
        -I"$(dirname "$0")/../src" -I"$(dirname "$0")/../third_party" \
        "$TMPDIR/uci_live_test.cpp" "$(dirname "$0")/../src/chess.cpp" -o "$TESTBIN/uci_live_test" 2>&1; then
        if PLUSACHESS_STOCKFISH="$ENGINE" "$TESTBIN/uci_live_test"; then
            pass=$((pass+1))
        else
            echo "FAIL: uci bridge live test"
            fail=$((fail+1))
        fi
    else
        echo "FAIL: uci bridge live test did not compile"
        fail=$((fail+1))
    fi
else
    pass=$((pass+1))  # skipped: no engine via env, PATH, or engines/
fi

echo ""
echo "Results: $pass passed, $fail failed"
[ "$fail" -eq 0 ] || exit 1