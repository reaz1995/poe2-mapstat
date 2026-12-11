// Experience tables (generated from the game files by tools/update_from_game.py) and the level difference penalty.
#include "experience.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace xp {

// kTotal (level totals) and kMonsterXp (monster base experience), from the game files.
#include "experience_tables.inc"

uint64_t toNextLevel(int level) {
    if (level < 1 || level >= 100) return 0;
    return kTotal[level] - kTotal[level - 1];
}

int safeRange(int charLevel) { return 3 + std::max(charLevel, 1) / 16; }

int monsterExp(int level) { return kMonsterXp[std::clamp(level, 1, 99) - 1]; }

double penaltyMultiplier(int charLevel, int areaLevel) {
    int ed = std::max(std::abs(charLevel - areaLevel) - safeRange(charLevel), 0);
    if (ed == 0) return 1.0;
    double l = charLevel + 5.0;
    return std::pow(l / (l + std::pow((double)ed, 2.5)), 1.5);
}

int bestArea(int charLevel, double bonus) {
    int best = 1;
    for (int a = 2; a <= 99; ++a)
        if (expectedExp(charLevel, a, bonus) > expectedExp(charLevel, best, bonus) * (1 + 1e-9)) best = a;
    return best;
}

std::string bestAreaText(int charLevel, double bonus) {
    int lo = bestArea(charLevel, bonus), hi = lo;
    double top = expectedExp(charLevel, lo, bonus);
    while (hi < 99 && expectedExp(charLevel, hi + 1, bonus) >= top * (1 - 1e-9)) ++hi;
    return hi > lo ? std::to_string(lo) + "-" + std::to_string(hi) : std::to_string(lo);
}

}  // namespace xp
