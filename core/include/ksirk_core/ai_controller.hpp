#pragma once

#include "ksirk_core/game_engine.hpp"

#include <cstdint>

namespace ksirk::core {

enum class AiActionType {
    None = 0,
    PlacedArmies = 1,
    Attacked = 2,
    Invaded = 3,
    Shifted = 4,
    EndedTurn = 5,
    ClaimedCountry = 6,
};

struct AiStepResult {
    AiActionType action = AiActionType::None;
    int playerId = -1;
    int fromCountryIndex = -1;
    int toCountryIndex = -1;
    std::uint32_t armyCount = 0;
    AttackOutcome attackOutcome;
};

// Pure C++20 tactical Risk AI controller inspired by KsirK's Colson AI.
// Drives GameEngine via either single steps (for UI animations) or full turns.
class AiController {
public:
    AiController() = default;

    // Optimal Risk defense dice choice: min(2, defenderArmies).
    static unsigned int chooseDefenseDice(std::uint32_t defenderArmies);

    // Execute one discrete AI action for the current player.
    AiStepResult step(GameEngine& engine);

    // Execute actions until the current player's turn ends, player changes, or game ends.
    // Returns the number of steps executed (capped by maxSteps as a safety guard).
    int playTurn(GameEngine& engine, int maxSteps = 200);

private:
    int chooseClaimCountry(const GameEngine& engine, int playerId, int targetContinent) const;
    int chooseTargetContinent(const GameEngine& engine, int playerId) const;
    int choosePlacementCountry(const GameEngine& engine, int playerId, int targetContinent) const;
    bool chooseBestAttack(const GameEngine& engine, int playerId, int targetContinent, int& outFrom, int& outTo) const;
    std::uint32_t chooseInvasionAmount(const GameEngine& engine, int playerId) const;
    bool chooseFortificationShift(const GameEngine& engine, int playerId, int& outFrom, int& outTo, std::uint32_t& outCount) const;

    std::uint32_t adjacentEnemyArmies(const GameEngine& engine, int countryIndex, int playerId) const;
    int countAdjacentEnemies(const GameEngine& engine, int countryIndex, int playerId) const;
    int continentOfCountry(const WorldDefinition& world, int countryIndex) const;
};

} // namespace ksirk::core
