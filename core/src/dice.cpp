#include "ksirk_core/dice.hpp"

#include <algorithm>
#include <functional>

namespace ksirk::core {

Dice::Dice(std::uint32_t seed)
    : m_rng(seed)
{
}

Dice::Dice()
    : m_rng(std::random_device{}())
{
}

unsigned int Dice::roll(unsigned int sides)
{
    if (sides == 0) {
        return 0;
    }
    std::uniform_int_distribution<unsigned int> dist(1, sides);
    return dist(m_rng);
}

unsigned int Dice::rollDefault(unsigned int sides)
{
    thread_local Dice defaultDice;
    return defaultDice.roll(sides);
}

CombatResult Dice::resolveDice(
    std::array<int, 3> attackerDice,
    std::array<int, 2> defenderDice,
    unsigned int defenderArmiesBefore)
{
    std::sort(attackerDice.begin(), attackerDice.end(), std::greater<int>{});
    std::sort(defenderDice.begin(), defenderDice.end(), std::greater<int>{});

    CombatResult result;
    result.attackerDice = attackerDice;
    result.defenderDice = defenderDice;

    if (attackerDice[0] > 0 && defenderDice[0] > 0) {
        if (attackerDice[0] > defenderDice[0]) {
            result.defenderLosses++;
        } else {
            result.attackerLosses++;
        }
    }

    if (attackerDice[1] > 0 && defenderDice[1] > 0) {
        if (attackerDice[1] > defenderDice[1]) {
            result.defenderLosses++;
        } else {
            result.attackerLosses++;
        }
    }

    result.defenderConquered = (result.defenderLosses >= defenderArmiesBefore);
    return result;
}

CombatResult Dice::resolveCombat(
    unsigned int attackDiceCount,
    unsigned int defendDiceCount,
    unsigned int defenderArmiesBefore)
{
    const unsigned int aCount = std::clamp(attackDiceCount, 1u, 3u);
    const unsigned int dCount = std::clamp(defendDiceCount, 1u, 2u);

    std::array<int, 3> aDice{-1, -1, -1};
    std::array<int, 2> dDice{-1, -1};

    for (unsigned int i = 0; i < aCount; ++i) {
        aDice[i] = static_cast<int>(roll(6));
    }
    for (unsigned int i = 0; i < dCount; ++i) {
        dDice[i] = static_cast<int>(roll(6));
    }

    return resolveDice(aDice, dDice, defenderArmiesBefore);
}

} // namespace ksirk::core
