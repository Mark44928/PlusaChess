#pragma once
// Coach personas shared with the web build (mirrored as COACHES in data.js).
// Each coach has its own look (avatar piece + accent) and voice for the six
// move verdicts plus a positional hint nudge.
#include <string>

namespace plusachess {

struct CoachPersona {
    const char* id;
    const char* name;
    const char* title;
    const char* tagline;
    const char* avatar;  // piece code used by the web (e.g. wN)
    const char* accent;  // hex accent color
    const char* best;
    const char* excellent;
    const char* good;
    const char* inaccuracy;
    const char* mistake;
    const char* blunder;
    const char* hint;
};

inline const CoachPersona* coachList() {
    static const CoachPersona kCoaches[] = {
        {"nora", "Coach Nora", "Patient Teacher",
         "Warm, clear feedback that builds solid fundamentals.",
         "wN", "#81b64c",
         "Beautiful - that's the move I wanted to see!",
         "Excellent! You kept the pressure right where it belongs.",
         "Solid choice. There was a sharper idea, but this works.",
         "Almost - take a breath and check what your opponent threatens.",
         "That lets the advantage slip. Look for checks, captures and threats first.",
         "Ouch, that one hurts. Pause and scan forcing moves before you commit.",
         "Ask yourself: what is my opponent threatening, and which piece is doing the most work?"},
        {"blaze", "Coach Blaze", "Hype Trainer",
         "High-energy coaching that celebrates every good idea.",
         "wQ", "#f7c631",
         "BOOM! Top move - absolute fire!",
         "Massive! That's exactly the energy we need.",
         "Nice, solid. But I know you've got a flashier one in you.",
         "Close! Don't rush - spot the tactic before you fire.",
         "Whoa, that one stings. Reset and hunt for a forcing move.",
         "Blunder alert! Deep breath - checks, captures, threats, then move.",
         "Find the most forcing move on the board - checks, captures, threats!"},
        {"owl", "Professor Owl", "Positional Sage",
         "Calm, patient lessons about plans and piece activity.",
         "bB", "#5b9bd5",
         "Precisely right. That move improves your position and restricts theirs.",
         "Very strong. Your pieces are working together harmoniously.",
         "Reasonable. Consider whether a more active plan existed.",
         "A slight concession. Ask what your opponent's plan is now.",
         "This disrupts your structure. Prioritise king safety and piece activity.",
         "A serious lapse. Step back and evaluate the position before moving.",
         "Look at the whole board: improve your worst-placed piece or secure your king."},
        {"rook", "Rook", "Street Coach",
         "Blunt, fearless table talk with zero sugar-coating.",
         "bR", "#fa412d",
         "Yeah, that's the move. Cold-blooded.",
         "Strong. Don't get cocky - keep pressing.",
         "Fine, but you left a sharper shot on the table.",
         "Loose. You're giving away tempo for nothing.",
         "That's sloppy. You just handed them a free chance.",
         "What was that?! Slow down and actually calculate.",
         "Stop guessing. Look for the move that creates a real threat."},
        {"nibbles", "Nibbles", "Chaotic Oracle",
         "A mysterious chess cat with playful, prophetic wisdom.",
         "wP", "#b56cff",
         "Hehe, purrfect. The prophecy holds.",
         "Sharp claws! The board bends to your will.",
         "A tidy paw. Something shinier was hiding, though.",
         "A whisker off. The mouse is getting away.",
         "You batted at a shadow - the trap was right there.",
         "Oh no, you knocked the pieces off the table. Again.",
         "Follow the scent: what becomes stronger if you move it?"},
    };
    return kCoaches;
}

inline constexpr int kCoachCount = 5;
inline constexpr int kDefaultCoach = 0;

inline const CoachPersona& coachAt(int idx) {
    int n = kCoachCount;
    return coachList()[((idx % n) + n) % n];
}

// verdict index: 0 Best, 1 Excellent, 2 Good, 3 Inaccuracy, 4 Mistake, 5 Blunder.
inline const char* coachVerdictLine(const CoachPersona& c, int verdict) {
    switch (verdict) {
        case 0: return c.best;
        case 1: return c.excellent;
        case 2: return c.good;
        case 3: return c.inaccuracy;
        case 4: return c.mistake;
        case 5: return c.blunder;
        default: return c.good;
    }
}

}  // namespace plusachess
