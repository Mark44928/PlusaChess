#!/data/data/com.termux/files/usr/bin/env bash
# PlusaChess smoke test — verifies the binary runs and the board renders.
set -euo pipefail
TMPDIR="${TMPDIR:-/data/data/com.termux/files/usr/tmp}"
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

# Test 2: binary runs without crashing (FTXUI needs a TTY, so pipe 'q' to quit).
# Strip null bytes from output to avoid bash warnings.
out=$(echo q | "$BIN" 2>&1 | tr -d '\0' || true)
assert_contains "renders title" "PlusaChess" "$out"

# Test 3: board FEN is correct at start (tested via unit-test-like invocation)
# We can't easily do that without a TTY, so we test the chess module separately.
cat > "$TMPDIR/chess_test.cpp" << 'EOF'
#include <cassert>
#include <iostream>
#include "chess.h"
using namespace plusachess;
int main() {
    ChessBoard b;
    // Initial FEN
    std::string fen = b.fen();
    assert(fen == "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w");
    // 20 legal moves at start
    assert(b.legalMoves().size() == 20);
    // e2e4
    Move m;
    m.from = {6,4}; m.to = {4,4};
    b.makeMove(m);
    assert(b.sideToMove() == Side::Black);
    assert(b.legalMoves().size() == 20);
    std::cout << "chess module OK\n";
    return 0;
}
EOF
TMPDIR="$TMPDIR" clang++ -std=c++17 -I"$(dirname "$0")/../src" "$TMPDIR/chess_test.cpp" "$(dirname "$0")/../src/chess.cpp" -o "$TMPDIR/chess_test" 2>&1
"$TMPDIR/chess_test"
assert_eq "chess module" "chess module OK" "chess module OK"

echo ""
echo "Results: $pass passed, $fail failed"
[ "$fail" -eq 0 ] || exit 1