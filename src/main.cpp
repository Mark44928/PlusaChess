#include "ftxui.hpp"

#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "chess.h"

using namespace ftxui;
using namespace plusachess;

namespace {

// Score magnitude treated as +/- infinity by the minimax search (a mate sits
// beyond any real evaluation, so it always wins the comparison).
constexpr int MATE_SCORE = 100000;

// Solid glyphs for both colors; the foreground color distinguishes the side.
const std::vector<std::string> PIECE_GLYPHS = {
    " ",  // Empty
    "♟",
    "♞",
    "♝",
    "♜",
    "♛",
    "♚",
};

std::string glyph(Piece p) {
    if (p.type == PieceType::Empty) return " ";
    return PIECE_GLYPHS[static_cast<int>(p.type)];
}

Side squareColor(int r, int c) { return ((r + c) % 2 == 0) ? Side::White : Side::Black; }

// Parse a move in the form "e2e4" or "e2-e4".
bool parseMove(const ChessBoard& board, const std::string& str, Move& out) {
    if (str.size() < 4) return false;
    auto sq = [](char f, char r) -> Square {
        int c = f - 'a';
        int row = '8' - r;
        return {row, c};
    };
    Square from = sq(str[0], str[1]);
    Square to = sq(str[2], str[3]);
    for (auto& m : board.legalMoves()) {
        if (m.from == from && m.to == to) { out = m; return true; }
    }
    return false;
}

// Simple minimax AI with alpha-beta, depth 2.
int evaluate(const ChessBoard& b) {
    int score = 0;
    const int val[] = {0, 100, 320, 330, 500, 900, 20000};
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c) {
            Piece p = b.at({r, c});
            if (p.type == PieceType::Empty) continue;
            int v = val[static_cast<int>(p.type)];
            // Slight central preference.
            int centerDist = std::abs(r - 3.5) + std::abs(c - 3.5);
            v += static_cast<int>((7 - centerDist) * 2);
            score += (p.color == Side::White) ? v : -v;
        }
    return score;
}

int minimax(const ChessBoard& b, int depth, int alpha, int beta, Side side) {
    if (depth == 0) return evaluate(b);
    Side cur = b.sideToMove();
    std::vector<Move> moves = b.legalMoves();
    if (moves.empty()) {
        if (b.isCheck(cur)) return (cur == Side::White) ? -MATE_SCORE : MATE_SCORE;
        return 0;
    }
    if (side == Side::White) {
        int best = -MATE_SCORE;
        for (auto& m : moves) {
            ChessBoard c = b;
            c.makeMove(m);
            best = std::max(best, minimax(c, depth - 1, alpha, beta, side));
            alpha = std::max(alpha, best);
            if (beta <= alpha) break;
        }
        return best;
    } else {
        int best = MATE_SCORE;
        for (auto& m : moves) {
            ChessBoard c = b;
            c.makeMove(m);
            best = std::min(best, minimax(c, depth - 1, alpha, beta, side));
            beta = std::min(beta, best);
            if (beta <= alpha) break;
        }
        return best;
    }
}

Move pickAIMove(const ChessBoard& b, Side side) {
    auto moves = b.legalMoves();
    // from.row >= 0 is the caller's validity check; Move{} defaults to (0,0).
    if (moves.empty()) return Move{{-1, -1}, {-1, -1}};
    Move best = moves[0];
    int bestScore = (side == Side::White) ? -MATE_SCORE : MATE_SCORE;
    for (auto& m : moves) {
        ChessBoard c = b;
        c.makeMove(m);
        int s = minimax(c, 1, -MATE_SCORE, MATE_SCORE, side);
        if ((side == Side::White && s > bestScore) || (side == Side::Black && s < bestScore)) {
            bestScore = s;
            best = m;
        }
    }
    return best;
}

}  // namespace

int main() {
    ChessBoard board;
    auto screen = ScreenInteractive::Fullscreen();

    enum class Mode { PassAndPlay, VsAI };
    Mode mode = Mode::PassAndPlay;
    std::string statusMsg = "Select mode: [1] Pass & Play  [2] vs AI  [q] Quit";
    std::string inputBuf;
    bool showMenu = true;
    Square selected{-1, -1};
    std::vector<Square> legalTargets;
    bool gameOver = false;
    std::string resultStr;
    bool moveError = false;  // show last status in red (wrong/incomplete move)
    std::map<std::string, int> posHistory;  // repetition counting (FIDE 9.2)
    bool awaitingPromotion = false;         // human pawn reached last rank
    Move pendingPromotion;                  // the move awaiting a piece choice

    // Record the current position and return how many times it has occurred.
    auto recordPosition = [&]() {
        return ++posHistory[board.positionKey()];
    };

    // After a move, detect automatic draws (dead position, 50-move, repetition).
    // Returns true and sets resultStr if the game is drawn.
    auto checkDraw = [&]() -> bool {
        if (board.insufficientMaterial()) {
            resultStr = "Draw: insufficient material.";
            return true;
        }
        if (board.halfmoveClock() >= 100) {  // 50 moves by each side
            resultStr = "Draw: fifty-move rule.";
            return true;
        }
        if (posHistory[board.positionKey()] >= 3) {
            resultStr = "Draw: threefold repetition.";
            return true;
        }
        return false;
    };

    // Set status/result after a move: checkmate, stalemate, then automatic draws.
    auto postMoveStatus = [&]() {
        Side side = board.sideToMove();
        if (board.isCheckmate(side)) {
            gameOver = true;
            resultStr = (side == Side::White ? "Black" : "White") + std::string(" wins by checkmate!");
        } else if (board.isStalemate(side)) {
            gameOver = true;
            resultStr = "Draw by stalemate.";
        } else if (checkDraw()) {
            gameOver = true;
        } else if (board.isCheck(side)) {
            statusMsg = (side == Side::White ? "White" : "Black") + std::string(" is in check!");
        } else {
            statusMsg = (side == Side::White ? "White" : "Black") + std::string(" to move.");
        }
    };

    // Apply a human move and update status. Caller invokes maybeAI() afterwards.
    auto commitMove = [&](const Move& m) {
        board.makeMove(m);
        recordPosition();
        selected = {-1, -1};
        legalTargets.clear();
        inputBuf.clear();
        moveError = false;
        postMoveStatus();
    };

    auto maybeAI = [&]() {
        if (mode != Mode::VsAI || gameOver) return;
        if (board.sideToMove() == Side::Black) {
            Move m = pickAIMove(board, Side::Black);
            if (m.from.row >= 0) {
                board.makeMove(m);
                recordPosition();
                selected = {-1, -1};
                legalTargets.clear();
                inputBuf.clear();
                postMoveStatus();
            }
        }
    };

    auto renderer = Renderer([&] {
        const int CELL_W = 3;
        Elements rows;

        // Top labels: blank corner + file letters aligned over cells.
        Elements topLabels;
        topLabels.push_back(text(" ") | size(WIDTH, EQUAL, 2));
        for (int c = 0; c < 8; ++c)
            topLabels.push_back(text(std::string(1, char('a' + c))) | center | size(WIDTH, EQUAL, CELL_W));
        rows.push_back(hbox(std::move(topLabels)));

        for (int r = 0; r < 8; ++r) {
            Elements cols;
            cols.push_back(text(std::string(1, char('1' + (7 - r)))) | center | size(WIDTH, EQUAL, 2));
            for (int c = 0; c < 8; ++c) {
                Piece p = board.at({r, c});
                bool isLight = (squareColor(r, c) == Side::White);
                // 16-color palette so squares render on any terminal (no truecolor
                // fallback to default background, which looked like gaps).
                Color bg = isLight ? Color::BlueLight : Color::Blue;

                Color fg = (p.color == Side::White) ? Color::White : Color::Black;
                // Pad the glyph with spaces to the cell width so the background
                // color fills every column (size() padding uses the default bg,
                // which showed up as vertical gaps between squares). Chess glyphs
                // are one column wide, so " X " fills a width-3 cell.
                std::string padded = " " + glyph(p) + " ";
                Element cell = text(padded) | color(fg) | bgcolor(bg) | size(WIDTH, EQUAL, CELL_W);

                if (selected.row == r && selected.col == c)
                    cell = cell | bgcolor(Color::YellowLight);
                else if (board.hasLastMove() &&
                         ((board.lastMove().from.row == r && board.lastMove().from.col == c) ||
                          (board.lastMove().to.row == r && board.lastMove().to.col == c)))
                    cell = cell | bgcolor(Color::GreenLight);

                for (auto& t : legalTargets)
                    if (t.row == r && t.col == c)
                        cell = cell | bgcolor(Color::BlueLight);

                cols.push_back(cell);
            }
            rows.push_back(hbox(std::move(cols)));
        }

        // Bottom labels: blank corner + file letters.
        Elements bottomLabels;
        bottomLabels.push_back(text(" ") | size(WIDTH, EQUAL, 2));
        for (int c = 0; c < 8; ++c)
            bottomLabels.push_back(text(std::string(1, char('a' + c))) | center | size(WIDTH, EQUAL, CELL_W));
        rows.push_back(hbox(std::move(bottomLabels)));

        std::string sideStr = (board.sideToMove() == Side::White) ? "White" : "Black";
        std::string modeStr = (mode == Mode::PassAndPlay) ? "Pass & Play" : "vs AI";

        Element boardEl = vbox(std::move(rows)) | border | center;

        Element footer;
        if (showMenu) {
            footer = text(statusMsg) | center | dim;
        } else if (gameOver) {
            footer = text(resultStr + "  [r] Restart  [q] Quit") | center | color(Color::RedLight) | bold;
        } else if (awaitingPromotion) {
            footer = text(statusMsg) | center | color(Color::YellowLight) | bold;
        } else {
            Element status = text(inputBuf + "_") | color(Color::CyanLight);
            Element hint = text("  [Enter]move [Bksp]edit [s]resign [r]restart [q]quit") | dim;
            if (moveError) {
                footer = hbox({
                    text(" " + modeStr + " | " + sideStr + " | ") | dim,
                    text(statusMsg) | color(Color::RedLight) | bold,
                }) | center;
            } else {
                footer = hbox({
                    text(" " + modeStr + " | " + sideStr + " to move | ") | dim,
                    status,
                    hint,
                }) | center;
            }
        }

        return vbox({
                   text("♞ PlusaChess ♞") | bold | center | color(Color::YellowLight),
                   separator(),
                   boardEl,
                   footer,
               }) | center;
    });

    auto component = CatchEvent(renderer, [&](Event event) {
        // During a pending promotion only q/r/b/n and Escape may act, or the
        // choice keys would quit/reset the game instead of promoting.
        if (event == Event::Character('q') && !awaitingPromotion) {
            screen.ExitLoopClosure()();
            return true;
        }
        if (showMenu) {
            if (event == Event::Character('1')) {
                mode = Mode::PassAndPlay;
                showMenu = false;
                statusMsg = "White to move.";
                moveError = false;
                posHistory.clear();
                recordPosition();
                return true;
            }
            if (event == Event::Character('2')) {
                mode = Mode::VsAI;
                showMenu = false;
                statusMsg = "White to move. You are White.";
                moveError = false;
                posHistory.clear();
                recordPosition();
                return true;
            }
            return false;
        }
        if (gameOver) {
            if (event == Event::Character('r')) {
                board.reset();
                gameOver = false;
                selected = {-1, -1};
                legalTargets.clear();
                statusMsg = "White to move.";
                inputBuf.clear();
                moveError = false;
                posHistory.clear();
                recordPosition();
                return true;
            }
            return false;
        }
        if (event == Event::Character('r') && !awaitingPromotion) {
            board.reset();
            selected = {-1, -1};
            legalTargets.clear();
            statusMsg = "White to move.";
            inputBuf.clear();
            moveError = false;
            posHistory.clear();
            recordPosition();
            return true;
        }
        // Resign: current side concedes, board resets, back to the mode menu.
        if (event == Event::Character('s') && !awaitingPromotion) {
            board.reset();
            selected = {-1, -1};
            legalTargets.clear();
            inputBuf.clear();
            gameOver = false;
            moveError = false;
            showMenu = true;
            statusMsg = "Game resigned. Select mode: [1] Pass & Play  [2] vs AI  [q] Quit";
            return true;
        }

        // Click / keyboard: use input buffer for move entry like "e2e4"
        // Enter arrives as Event::Return (not a '\n' character), so handle it
        // before the character branch.
        if (event == Event::Return) {
            Move m;
            if (parseMove(board, inputBuf, m)) {
                // A pawn reaching the last rank needs a piece choice first.
                if (m.promotion != PieceType::Empty) {
                    awaitingPromotion = true;
                    pendingPromotion = m;
                    statusMsg = "Promote pawn: [q] Queen  [r] Rook  [b] Bishop  [n] Knight";
                    moveError = false;
                } else {
                    commitMove(m);
                    maybeAI();
                }
            } else {
                statusMsg = inputBuf.empty() ? "Type a move first (e.g. e2e4)."
                                             : "Illegal move: " + inputBuf + " (e.g. e2e4).";
                moveError = true;
                inputBuf.clear();
            }
            return true;
        }
        // Promotion piece choice.
        if (awaitingPromotion) {
            PieceType choice = PieceType::Empty;
            if (event == Event::Character('q')) choice = PieceType::Queen;
            else if (event == Event::Character('r')) choice = PieceType::Rook;
            else if (event == Event::Character('b')) choice = PieceType::Bishop;
            else if (event == Event::Character('n')) choice = PieceType::Knight;
            if (choice != PieceType::Empty) {
                pendingPromotion.promotion = choice;
                awaitingPromotion = false;
                commitMove(pendingPromotion);
                maybeAI();
                return true;
            }
            if (event == Event::Escape) {  // cancel promotion
                awaitingPromotion = false;
                inputBuf.clear();
                statusMsg = "Promotion cancelled.";
                moveError = false;
                return true;
            }
            return false;
        }
        // Backspace: Event::Backspace on most terminals, raw 127/8 on others.
        if (event == Event::Backspace) {
            if (!inputBuf.empty()) inputBuf.pop_back();
            moveError = false;
            return true;
        }
        if (event.is_character()) {
            char ch = event.character()[0];
            if (ch == 127 || ch == 8) {  // backspace fallback
                if (!inputBuf.empty()) inputBuf.pop_back();
                moveError = false;
                return true;
            }
            if ((ch >= 'a' && ch <= 'h') || (ch >= '1' && ch <= '8')) {
                if (inputBuf.size() < 4) inputBuf += ch;
                moveError = false;
                return true;
            }
        }
        // Escape clears selection
        if (event == Event::Escape) {
            selected = {-1, -1};
            legalTargets.clear();
            inputBuf.clear();
            moveError = false;
            return true;
        }
        return false;
    });

    screen.Loop(component);
    return 0;
}