#pragma once

#include <array>
#include <cstdint>
#include <random>

namespace ksirk::core {

struct CombatResult {
    std::array<int, 3> attackerDice{-1, -1, -1};
    std::array<int, 2> defenderDice{-1, -1};
    std::uint32_t attackerLosses = 0;
    std::uint32_t defenderLosses = 0;
    bool defenderConquered = false;
};

class Dice {
public:
    explicit Dice(std::uint32_t seed);
    Dice();

    // Roll a single die in [1, sides] (default 6).
    unsigned int roll(unsigned int sides = 6);

    // Resolve a single Risk combat exchange matching KsirK's exact rules
    // (attacker rolls 1..3 dice, defender rolls 1..2 dice, ties go to defender).
    CombatResult resolveCombat(
        unsigned int attackDiceCount,
        unsigned int defendDiceCount,
        unsigned int defenderArmiesBefore);

    // Thread-local default roll helper (used by legacy Qt Dice::roll wrapper).
    static unsigned int rollDefault(unsigned int sides = 6);

    // Pure deterministic resolution given already-rolled dice values (for testing).
    static CombatResult resolveDice(
        std::array<int, 3> attackerDice,
        std::array<int, 2> defenderDice,
        unsigned int defenderArmiesBefore);

private:
    std::mt19937 m_rng;
};

} // namespace ksirk::core
