#pragma once
// Chess-analytics core for PlusaChess "Game analysis" (key A) — the
// Chess.com-style review, computed with the bundled Stockfish engine.
//
// Everything in here is pure math over engine numbers (no board, no engine,
// no I/O) so the smoke suite can pin it. The formulas are the published
// ones, credited where due:
//   - Win% and per-move accuracy: lichess.org/page/accuracy (public; the
//     logistic constant k = 0.00368208 was fit on 2300+ rapid games).
//   - Classification bands: Chess.com "Classification V2" expected-points
//     cutoffs (their EP curve is rating-dependent and unpublished; we use
//     the public logistic with lichess's k, which the ecosystem shares).
//   - Mate handling: lichess lila Advice.scala (mate created/lost bands at
//     ±700/±999 cp; delayed mate is not flagged).
// Deliberately absent: Brilliant/Great/Book/Tricky/Miss — all rating-
// dependent or unpublished on chess.com's side.
//
// Analysis engine conventions (main.cpp): one Stockfish search per position
// at kAnalysisDepth with a per-ply movetime cap. UCI scores are side-to-move
// relative, so the worker records whose turn each searched position had and
// the Eval helpers here normalize to White before any math.

#include <cmath>
#include <sstream>
#include <string>
#include <vector>

#include "chess.h"
#include "uci.h"  // matchUciMove for best-move validation downstream

namespace plusachess {
namespace analysis {

// Win% logistic constant (lichess, since 2022), cp clamp, and the finite
// cp stand-in for mates: a mate dwarfs any cp eval.
inline constexpr double kWinK = 0.00368208;
inline constexpr int kCpClamp = 1000;
inline constexpr int kMateCp = 10000;

enum class Verdict { Best, Excellent, Good, Inaccuracy, Mistake, Blunder };

// One engine result as UCI reports it. The spec is explicit: "the score
// from the engine's point of view" — cp and mate are SIDE-TO-MOVE relative
// (fishnet, scalachess and every serious wrapper normalize before use).
// isMate && mate == 0 means the side to move is checkmated NOW.
struct Eval {
    int cp = 0;
    int mate = 0;
    bool isMate = false;
    bool stmIsWhite = true;
};

// White-relative mate: > 0 White mates in |mate|, < 0 Black does.
inline int whiteMate(const Eval& e) { return e.stmIsWhite ? e.mate : -e.mate; }

// White win% (0-100) from one raw engine result; cp clamped ±1000.
inline double whiteWinPercent(const Eval& e) {
    if (e.isMate) {
        if (e.mate == 0) return e.stmIsWhite ? 0.0 : 100.0;  // stm is mated
        return whiteMate(e) > 0 ? 100.0 : 0.0;
    }
    double c = static_cast<double>(e.cp);
    if (c > kCpClamp) c = kCpClamp;
    if (c < -kCpClamp) c = -kCpClamp;
    return 50.0 + 50.0 * (2.0 / (1.0 + std::exp(-kWinK * c)) - 1.0);
}

// Mover-relative win%.
inline double moverWinPercent(const Eval& e, bool moverIsWhite) {
    return moverIsWhite ? whiteWinPercent(e) : 100.0 - whiteWinPercent(e);
}

// Expected points (0-1) for classification: the logistic, mate = 1/0.
inline double expectedPoints(const Eval& e, bool moverIsWhite) {
    if (e.isMate) {
        const bool moverMates = e.mate == 0
            ? (moverIsWhite != e.stmIsWhite)  // stm is mated; mover is the other side
            : ((whiteMate(e) > 0) == moverIsWhite);
        return moverMates ? 1.0 : 0.0;
    }
    double c = static_cast<double>(e.cp);
    if (c > kCpClamp) c = kCpClamp;
    if (c < -kCpClamp) c = -kCpClamp;
    const double epWhite = 1.0 / (1.0 + std::exp(-kWinK * c));
    return moverIsWhite ? epWhite : 1.0 - epWhite;
}

// Per-move accuracy from the win% drop (lichess formula), clamped 0-100.
inline double moveAccuracy(double winBefore, double winAfter) {
    const double drop = winBefore - winAfter;
    double acc = 103.1668 * std::exp(-0.04354 * drop) - 3.1669;
    if (acc < 0.0) acc = 0.0;
    if (acc > 100.0) acc = 100.0;
    return acc;
}

// White-relative finite cp stand-in for ACPL/sparkline math: mates map to
// ±(kMateCp - 10n), mated-now to ∓kMateCp.
inline int evalToCp(const Eval& e) {
    if (!e.isMate) return e.cp;
    if (e.mate == 0) return e.stmIsWhite ? -kMateCp : kMateCp;
    const int wm = whiteMate(e);
    const int n = wm > 0 ? wm : -wm;
    const int v = kMateCp - (n < 990 ? n * 10 : 9900);
    return wm > 0 ? v : -v;
}

// The classification. playedBest short-circuits (lichess never judges the
// engine's top move); mate rules override the cp bands (ported from lila's
// MateAdvice); otherwise the Chess.com V2 expected-points-loss bands.
// before/after are raw UCI results with stm recorded: before's stm is the
// mover (so before.cp/mate are already mover-relative) and after's stm is
// the opponent (so after's signs flip for the mover).
inline Verdict classifyMove(bool playedBest, double epLoss,
                            const Eval& before, const Eval& after) {
    if (playedBest) return Verdict::Best;
    // Raw side-to-move polarity: after's stm is the opponent.
    const bool hadMateBefore = before.isMate && before.mate > 0;  // mover mates
    const bool againstMover = after.isMate && after.mate > 0;     // opponent mates
    if (againstMover) {
        if (hadMateBefore) return Verdict::Blunder;  // threw away your own mate
        // Mate created against the mover: bands on the mover's own pre-move
        // eval (lila: a mate score leaves cp unset, i.e. the else branch).
        if (before.isMate) return Verdict::Blunder;
        if (before.cp < -999) return Verdict::Inaccuracy;
        if (before.cp < -700) return Verdict::Mistake;
        return Verdict::Blunder;
    }
    if (hadMateBefore && after.isMate)
        return Verdict::Good;  // own mate reshaped or realized, not lost
    if (hadMateBefore) {
        // Mate evaporated: bands on the mover's own post-move eval.
        const int own = -after.cp;  // after's stm is the opponent
        if (own > 999) return Verdict::Inaccuracy;
        if (own > 700) return Verdict::Mistake;
        return Verdict::Blunder;
    }
    // Expected-points-loss bands (Chess.com V2 cutoffs). A zero-or-negative
    // loss on a NON-top move is search noise, not brilliance — ★ stays
    // reserved for the engine's actual choice (the playedBest short-circuit).
    if (epLoss <= 0.02) return Verdict::Excellent;
    if (epLoss <= 0.05) return Verdict::Good;
    if (epLoss <= 0.10) return Verdict::Inaccuracy;
    if (epLoss <= 0.20) return Verdict::Mistake;
    return Verdict::Blunder;
}

inline const char* verdictName(Verdict v) {
    switch (v) {
        case Verdict::Best: return "Best";
        case Verdict::Excellent: return "Excellent";
        case Verdict::Good: return "Good";
        case Verdict::Inaccuracy: return "Inaccuracy";
        case Verdict::Mistake: return "Mistake";
        case Verdict::Blunder: return "Blunder";
    }
    return "?";
}

inline const char* verdictGlyph(Verdict v) {
    switch (v) {
        case Verdict::Best: return "★";
        case Verdict::Excellent: return "!";
        case Verdict::Good: return "✓";
        case Verdict::Inaccuracy: return "?!";
        case Verdict::Mistake: return "?";
        case Verdict::Blunder: return "??";
    }
    return "?";
}

// One analysed ply, ready for display and aggregation.
struct Ply {
    std::string san;        // the move played
    std::string bestSan;    // the engine's choice ("" when it is the played move)
    Verdict verdict = Verdict::Best;
    double accuracy = 100.0;
    int lossCp = 0;             // mover-relative centipawn loss
    double winBefore = 50.0;    // mover win% before the move
    double winAfter = 50.0;     // mover win% after
    bool moverWhite = true;
    int phase = 1;              // 1 opening, 2 middlegame, 3 endgame
    std::string evalStr;        // white-relative eval after the move, display form
    std::string label;          // PGN-style row label ("12. " or "12... ")
};

// Phase split (a documented approximation of chess.com's): opening = first
// 10 full moves; endgame = move 25+ or sparse material (both sides' non-pawn
// pieces worth <= 13 points); middlegame otherwise. Pure: parses the FEN it
// is given (field 1 placement, field 6 fullmove).
inline int phaseOfFen(const std::string& fen) {
    std::vector<std::string> f;
    size_t start = 0;
    while (start <= fen.size() && f.size() < 6) {
        size_t sp = fen.find(' ', start);
        if (sp == std::string::npos) { f.push_back(fen.substr(start)); break; }
        f.push_back(fen.substr(start, sp - start));
        start = sp + 1;
    }
    if (f.empty()) return 2;
    int nonPawn = 0;
    for (char ch : f[0]) {
        switch (ch) {
            case 'q': case 'Q': nonPawn += 9; break;
            case 'r': case 'R': nonPawn += 5; break;
            case 'b': case 'B': case 'n': case 'N': nonPawn += 3; break;
            default: break;
        }
    }
    int fullmove = 1;
    if (f.size() >= 6) {
        fullmove = 0;
        for (char ch : f[5]) {
            if (ch < '0' || ch > '9') { fullmove = 1; break; }
            fullmove = fullmove * 10 + (ch - '0');
        }
        if (fullmove < 1) fullmove = 1;
    }
    if (fullmove <= 10) return 1;
    if (fullmove >= 25 || nonPawn <= 13) return 3;
    return 2;
}

// Eval glyph strip: one character per ply from White's win% (the graph
// Chess.com draws; we render it as ▁▂▃▄▅▆▇█).
inline std::string winGlyph(double wp) {
    static const char* const kBars[9] = {" ", "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
    if (wp < 0.0) wp = 0.0;
    if (wp > 100.0) wp = 100.0;
    int idx = static_cast<int>(wp / 12.5 + 0.5);
    if (idx < 0) idx = 0;
    if (idx > 8) idx = 8;
    return kBars[idx];
}

// The UCI string of a game Move (the shape matchUciMove/Stockfish speak).
inline std::string uciString(const Move& m) {
    std::string out;
    out += static_cast<char>('a' + m.from.col);
    out += static_cast<char>('1' + (7 - m.from.row));
    out += static_cast<char>('a' + m.to.col);
    out += static_cast<char>('1' + (7 - m.to.row));
    switch (m.promotion) {
        case PieceType::Queen: out += 'q'; break;
        case PieceType::Rook: out += 'r'; break;
        case PieceType::Bishop: out += 'b'; break;
        case PieceType::Knight: out += 'n'; break;
        case PieceType::King: out += 'k'; break;
        default: break;
    }
    return out;
}

struct PlayerSummary {
    int plies = 0;
    int best = 0, excellent = 0, good = 0;
    int inaccuracy = 0, mistake = 0, blunder = 0;
    double accSum = 0.0;
    double cpLossSum = 0.0;
    double accuracy() const { return plies ? accSum / plies : 0.0; }
    double acpl() const { return plies ? cpLossSum / plies : 0.0; }
};

struct PhaseStat {
    int plies = 0;
    double accSum = 0.0;
    double accuracy() const { return plies ? accSum / plies : -1.0; }
};

struct Summary {
    PlayerSummary white, black;
    PhaseStat openW, midW, endW, openB, midB, endB;
};

// Deterministic one-line engine summary for the review overlay: the worst
// blunder (else erred move), then the accuracy comparison. Pure data from
// the analysis itself - no network, no model.
inline std::string coachLine(const Summary& s, const std::vector<Ply>& plies) {
    // Most severe loss: a blunder first (largest centipawn loss), else a
    // mistake. Inaccuracies are too noisy for a one-liner.
    int worst = -1;
    Verdict worstV = Verdict::Good;
    for (Verdict v : {Verdict::Blunder, Verdict::Mistake}) {
        for (size_t i = 0; i < plies.size(); ++i) {
            if (plies[i].verdict == v &&
                (worst < 0 || plies[i].lossCp > plies[static_cast<size_t>(worst)].lossCp)) {
                worst = static_cast<int>(i);
                worstV = v;
            }
        }
        if (worst >= 0) break;  // blunders outrank mistakes
    }
    std::ostringstream os;
    if (worst >= 0) {
        const Ply& p = plies[static_cast<size_t>(worst)];
        os << (p.moverWhite ? "White " : "Black ")
           << (worstV == Verdict::Blunder ? "blundered " : "erred ")
           << p.label << p.san;
        if (!p.bestSan.empty() && p.bestSan != p.san) os << " (best " << p.bestSan << ")";
        os << "; ";
    }
    os << static_cast<int>(s.white.accuracy() + 0.5) << "% vs "
       << static_cast<int>(s.black.accuracy() + 0.5) << "% accuracy";
    if (worst < 0 && s.white.mistake == 0 && s.black.mistake == 0 &&
        s.white.blunder == 0 && s.black.blunder == 0)
        os << " - clean game";
    return os.str();
}

// Aggregate analysed plies into per-player and per-phase summaries.
// Phase: opening = first 10 full moves, endgame = move 25+ or sparse
// material (computed by the caller into Ply::phase); documented as an
// approximation of chess.com's phase split.
inline Summary summarize(const std::vector<Ply>& plies) {
    Summary s;
    for (const Ply& p : plies) {
        PlayerSummary& ps = p.moverWhite ? s.white : s.black;
        ps.plies++;
        ps.accSum += p.accuracy;
        ps.cpLossSum += p.lossCp;
        switch (p.verdict) {
            case Verdict::Best: ps.best++; break;
            case Verdict::Excellent: ps.excellent++; break;
            case Verdict::Good: ps.good++; break;
            case Verdict::Inaccuracy: ps.inaccuracy++; break;
            case Verdict::Mistake: ps.mistake++; break;
            case Verdict::Blunder: ps.blunder++; break;
        }
        PhaseStat& ph = p.moverWhite
            ? (p.phase == 1 ? s.openW : p.phase == 2 ? s.midW : s.endW)
            : (p.phase == 1 ? s.openB : p.phase == 2 ? s.midB : s.endB);
        ph.plies++;
        ph.accSum += p.accuracy;
    }
    return s;
}

// Chess.com-style Report Card helpers (mirrored in data.js, pinned by the
// smoke suite). Rating label, tactics score from error counts, and the
// takeaway lines shown next to each player in Game Review.
inline const char* ratingLabel(double accuracy) {
    if (accuracy >= 90.0) return "Masterpiece";
    if (accuracy >= 80.0) return "Excellent";
    if (accuracy >= 70.0) return "Good";
    if (accuracy >= 55.0) return "Needs work";
    return "Beginner";
}

inline int tacticsScore(int inaccuracy, int mistake, int blunder) {
    int v = 100 - 18 * blunder - 8 * mistake - 3 * inaccuracy;
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    return v;
}

inline int skillScore(const PhaseStat& ps) {
    return ps.plies ? static_cast<int>(ps.accuracy() + 0.5) : -1;
}

inline std::vector<std::string> reportTakeaways(const PlayerSummary& ps, double openAcc,
                                                double midAcc, double endAcc) {
    const char* names[3] = {"opening", "middlegame", "endgame"};
    const double avgs[3] = {openAcc, midAcc, endAcc};
    int best = -1;
    for (int i = 0; i < 3; ++i) {
        if (avgs[i] >= 0.0 && (best < 0 || avgs[i] > avgs[best])) best = i;
    }
    std::vector<std::string> out;
    if (best >= 0 && avgs[best] >= 75.0) {
        out.push_back(std::string("Sharp ") + names[best] + " (" +
                      std::to_string(static_cast<int>(avgs[best] + 0.5)) + "%).");
    }
    if (ps.blunder) {
        out.push_back("Cut the blunders (" + std::to_string(ps.blunder) + ").");
    } else if (ps.mistake) {
        out.push_back("Cut the mistakes (" + std::to_string(ps.mistake) + ").");
    } else if (ps.inaccuracy) {
        out.push_back("Tighten up: " + std::to_string(ps.inaccuracy) +
                      (ps.inaccuracy == 1 ? " inaccuracy." : " inaccuracies."));
    } else {
        out.push_back("No blunders - clean calculation.");
    }
    return out;
}

}  // namespace analysis
}  // namespace plusachess