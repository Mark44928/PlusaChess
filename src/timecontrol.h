#pragma once
// Chess clock presets shared by the TUI (web keeps the same list in app.js).
#include <string>
#include <vector>

namespace plusachess {

struct TimeControl {
    const char* label;
    int baseSec;  // 0 = untimed
    int incSec;
};

inline const std::vector<TimeControl>& timeControlList() {
    static const std::vector<TimeControl> kControls = {
        {"Off", 0, 0},
        {"1+0", 60, 0},
        {"3+0", 180, 0},
        {"3+2", 180, 2},
        {"5+0", 300, 0},
        {"5+3", 300, 3},
        {"10+0", 600, 0},
        {"10+5", 600, 5},
        {"15+10", 900, 10},
        {"30+0", 1800, 0},
    };
    return kControls;
}

inline int timeControlCount() { return static_cast<int>(timeControlList().size()); }

inline const TimeControl& timeControlAt(int idx) {
    const auto& list = timeControlList();
    int n = static_cast<int>(list.size());
    return list[((idx % n) + n) % n];
}

inline constexpr int kDefaultTimeControl = 6;  // 10+0

}  // namespace plusachess
