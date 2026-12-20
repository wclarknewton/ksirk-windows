#include "ksirk_core/ai_controller.hpp"

#include <algorithm>
#include <limits>

namespace ksirk::core {

unsigned int AiController::chooseDefenseDice(std::uint32_t defenderArmies)
{
    return defenderArmies >= 2 ? 2u : 1u;
}

std::uint32_t AiController::adjacentEnemyArmies(
    const GameEngine& engine,
    int countryIndex,
    int playerId) const
{
    std::uint32_t total = 0;
    const auto& nbs = engine.world().countries[static_cast<std::size_t>(countryIndex)].neighbourIndices;
    for (int nb : nbs) {
        const auto& st = engine.countries()[static_cast<std::size_t>(nb)];
        if (st.ownerPlayerId != playerId) {
            total += st.armies;
        }
    }
    return total;
}

int AiController::countAdjacentEnemies(
    const GameEngine& engine,
    int countryIndex,
    int playerId) const
{
    int count = 0;
    const auto& nbs = engine.world().countries[static_cast<std::size_t>(countryIndex)].neighbourIndices;
    for (int nb : nbs) {
        if (engine.countries()[static_cast<std::size_t>(nb)].ownerPlayerId != playerId) {
            ++count;
        }
    }
    return count;
}

int AiController::continentOfCountry(const WorldDefinition& world, int countryIndex) const
{
    for (std::size_t i = 0; i < world.continents.size(); ++i) {
        const auto& members = world.continents[i].countryIndices;
        if (std::find(members.begin(), members.end(), countryIndex) != members.end()) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int AiController::chooseClaimCountry(
    const GameEngine& engine,
    int playerId,
    int targetContinent) const
{
    const auto& world = engine.world();
    int bestCountry = -1;
    double bestScore = -std::numeric_limits<double>::infinity();

    for (const auto& st : engine.countries()) {
        if (st.ownerPlayerId >= 0) {
            continue;
        }
        const int cIdx = st.countryIndex;
        const int contIdx = continentOfCountry(world, cIdx);
        double score = 0.0;

        if (contIdx >= 0) {
            const auto& cont = world.continents[static_cast<std::size_t>(contIdx)];
            int myCount = 0;
            int enemyCount = 0;
            for (int member : cont.countryIndices) {
                const int owner = engine.countries()[static_cast<std::size_t>(member)].ownerPlayerId;
                if (owner == playerId) ++myCount;
                else if (owner >= 0) ++enemyCount;
            }
            // Prefer uncontested or small high-value continents
            if (enemyCount == 0) {
                score += 20.0 + static_cast<double>(myCount) * 8.0
                    + (static_cast<double>(std::max(1, cont.bonus)) / static_cast<double>(std::max<std::size_t>(1, cont.countryIndices.size()))) * 12.0;
            } else {
                score += static_cast<double>(myCount) * 4.0 - static_cast<double>(enemyCount) * 1.5;
            }
            if (contIdx == targetContinent) {
                score += 10.0;
            }
        }

        // Prefer clustering next to own already-claimed territories
        for (int nb : world.countries[static_cast<std::size_t>(cIdx)].neighbourIndices) {
            if (engine.countries()[static_cast<std::size_t>(nb)].ownerPlayerId == playerId) {
                score += 5.0;
            }
        }

        if (score > bestScore) {
            bestScore = score;
            bestCountry = cIdx;
        }
    }
    return bestCountry;
}

int AiController::chooseTargetContinent(const GameEngine& engine, int playerId) const
{
    const auto& world = engine.world();
    const auto& player = engine.players()[static_cast<std::size_t>(playerId)];
    int bestContinent = -1;
    double bestScore = -1.0;

    for (std::size_t i = 0; i < world.continents.size(); ++i) {
        const auto& cont = world.continents[i];
        if (cont.countryIndices.empty()) {
            continue;
        }
        int owned = 0;
        for (int cIdx : cont.countryIndices) {
            if (engine.countries()[static_cast<std::size_t>(cIdx)].ownerPlayerId == playerId) {
                ++owned;
            }
        }
        // Skip already fully owned continents as conquest targets
        if (owned == static_cast<int>(cont.countryIndices.size())) {
            continue;
        }

        const double ratio = static_cast<double>(owned) / static_cast<double>(cont.countryIndices.size());
        const double bonusValue = static_cast<double>(std::max(1, cont.bonus)) / static_cast<double>(cont.countryIndices.size());
        double score = ratio * 10.0 + bonusValue * 3.0;

        // Strong priority if this continent is part of our secret goal
        if (player.goal.definition.type == GoalType::Continents) {
            const auto& req = player.goal.definition.continents;
            if (std::find(req.begin(), req.end(), cont.name) != req.end()) {
                score += 15.0;
            }
        }

        if (score > bestScore) {
            bestScore = score;
            bestContinent = static_cast<int>(i);
        }
    }
    return bestContinent;
}

int AiController::choosePlacementCountry(
    const GameEngine& engine,
    int playerId,
    int targetContinent) const
{
    const auto& world = engine.world();
    const auto& player = engine.players()[static_cast<std::size_t>(playerId)];

    int bestCountry = -1;
    double bestScore = -std::numeric_limits<double>::infinity();

    for (const auto& st : engine.countries()) {
        if (st.ownerPlayerId != playerId) {
            continue;
        }
        const int cIdx = st.countryIndex;
        const int enemyNbs = countAdjacentEnemies(engine, cIdx, playerId);
        const std::uint32_t enemyArmies = adjacentEnemyArmies(engine, cIdx, playerId);

        double score = 0.0;
        if (enemyNbs > 0) {
            // Border territory: prioritize threatened borders and staging areas
            score += 50.0;
            score += static_cast<double>(enemyArmies) * 2.5 - static_cast<double>(st.armies) * 1.2;

            // Bonus if we are defending an owned continent
            const int myCont = continentOfCountry(world, cIdx);
            if (myCont >= 0) {
                auto owner = engine.continentOwner(myCont);
                if (owner.has_value() && *owner == playerId) {
                    score += 12.0 + static_cast<double>(world.continents[static_cast<std::size_t>(myCont)].bonus);
                }
            }

            // Bonus if adjacent to an enemy inside our target continent or elimination target
            for (int nb : world.countries[static_cast<std::size_t>(cIdx)].neighbourIndices) {
                const auto& nbSt = engine.countries()[static_cast<std::size_t>(nb)];
                if (nbSt.ownerPlayerId == playerId) {
                    continue;
                }
                if (targetContinent >= 0 && continentOfCountry(world, nb) == targetContinent) {
                    score += 14.0;
                }
                if (player.goal.definition.type == GoalType::EliminatePlayer
                    && nbSt.ownerPlayerId == player.goal.targetPlayerId) {
                    score += 16.0;
                }
            }
        } else {
            // Interior territory: only useful if goal requires minimum armies per country
            score -= 20.0;
        }

        if (player.goal.definition.type == GoalType::Countries
            && player.goal.definition.nbArmiesByCountry > 0
            && st.armies < player.goal.definition.nbArmiesByCountry) {
            score += 8.0;
        }

        if (score > bestScore) {
            bestScore = score;
            bestCountry = cIdx;
        }
    }

    return bestCountry;
}

bool AiController::chooseBestAttack(
    const GameEngine& engine,
    int playerId,
    int targetContinent,
    int& outFrom,
    int& outTo) const
{
    const auto& world = engine.world();
    const auto& player = engine.players()[static_cast<std::size_t>(playerId)];

    double bestScore = 0.0; // Only attack when score > 0
    int bestFrom = -1;
    int bestTo = -1;

    for (const auto& from : engine.countries()) {
        if (from.ownerPlayerId != playerId || from.armies < 2) {
            continue;
        }
        const int fromIdx = from.countryIndex;
        for (int toIdx : world.countries[static_cast<std::size_t>(fromIdx)].neighbourIndices) {
            if (!engine.canAttack(fromIdx, toIdx)) {
                continue;
            }
            const auto& to = engine.countries()[static_cast<std::size_t>(toIdx)];

            const double ratio = static_cast<double>(from.armies - 1) / static_cast<double>(std::max(1u, to.armies));
            const int diff = static_cast<int>(from.armies) - static_cast<int>(to.armies);

            // Require a meaningful advantage unless a decisive strategic target
            const int toCont = continentOfCountry(world, toIdx);
            const bool inTargetCont = (targetContinent >= 0 && toCont == targetContinent);
            const bool breaksEnemyCont = (toCont >= 0 && engine.continentOwner(toCont).has_value());
            const bool isElimTarget = (player.goal.definition.type == GoalType::EliminatePlayer
                && to.ownerPlayerId == player.goal.targetPlayerId);
            const bool eliminatesEnemy = (engine.countOwnedCountries(to.ownerPlayerId) == 1);

            const bool favorable = (diff >= 2)
                || (from.armies >= 4 && ratio >= 1.25)
                || (from.armies >= 3 && to.armies == 1 && (inTargetCont || breaksEnemyCont || isElimTarget || eliminatesEnemy));

            if (!favorable) {
                continue;
            }

            double score = ratio * 10.0 + static_cast<double>(diff) * 2.0;
            if (inTargetCont) score += 8.0;
            if (breaksEnemyCont) score += 10.0;
            if (isElimTarget) score += 12.0;
            if (eliminatesEnemy) score += 14.0;

            if (score > bestScore) {
                bestScore = score;
                bestFrom = fromIdx;
                bestTo = toIdx;
            }
        }
    }

    if (bestFrom >= 0 && bestTo >= 0) {
        outFrom = bestFrom;
        outTo = bestTo;
        return true;
    }
    return false;
}

std::uint32_t AiController::chooseInvasionAmount(const GameEngine& engine, int playerId) const
{
    const int fromIdx = engine.pendingInvasionFrom();
    const int toIdx = engine.pendingInvasionTo();
    const std::uint32_t minMove = engine.minInvasionArmies();
    const std::uint32_t maxMove = engine.maxInvasionArmies();

    if (minMove >= maxMove) {
        return maxMove;
    }

    const std::uint32_t fromThreat = adjacentEnemyArmies(engine, fromIdx, playerId);
    const std::uint32_t toThreat = adjacentEnemyArmies(engine, toIdx, playerId);

    // If source is now completely safe interior, push all movable armies forward.
    if (fromThreat == 0) {
        return maxMove;
    }
    // If destination is safe interior, move only the minimum required.
    if (toThreat == 0) {
        return minMove;
    }

    // Split proportionally to adjacent enemy threat.
    const double totalThreat = static_cast<double>(fromThreat + toThreat);
    const double shareTo = static_cast<double>(toThreat) / totalThreat;
    const auto desired = static_cast<std::uint32_t>(shareTo * static_cast<double>(maxMove));
    return std::clamp(desired, minMove, maxMove);
}

bool AiController::chooseFortificationShift(
    const GameEngine& engine,
    int playerId,
    int& outFrom,
    int& outTo,
    std::uint32_t& outCount) const
{
    int bestFrom = -1;
    int bestTo = -1;
    std::uint32_t bestArmies = 0;
    double bestPriority = 0.0;

    for (const auto& from : engine.countries()) {
        if (from.ownerPlayerId != playerId || from.armies < 2) {
            continue;
        }
        // Only pull armies out of safe interior territories (0 enemy neighbors)
        if (countAdjacentEnemies(engine, from.countryIndex, playerId) > 0) {
            continue;
        }

        const std::uint32_t movable = from.armies - 1;
        for (int nb : engine.world().countries[static_cast<std::size_t>(from.countryIndex)].neighbourIndices) {
            if (!engine.canShift(from.countryIndex, nb)) {
                continue;
            }
            const std::uint32_t nbThreat = adjacentEnemyArmies(engine, nb, playerId);
            if (nbThreat == 0) {
                continue;
            }
            const double priority = static_cast<double>(movable) * 3.0 + static_cast<double>(nbThreat);
            if (priority > bestPriority) {
                bestPriority = priority;
                bestFrom = from.countryIndex;
                bestTo = nb;
                bestArmies = movable;
            }
        }
    }

    if (bestFrom >= 0 && bestTo >= 0 && bestArmies > 0) {
        outFrom = bestFrom;
        outTo = bestTo;
        outCount = bestArmies;
        return true;
    }
    return false;
}

AiStepResult AiController::step(GameEngine& engine)
{
    AiStepResult result;
    const int playerId = engine.currentPlayerId();
    result.playerId = playerId;

    if (playerId < 0 || engine.phase() == GamePhase::Setup || engine.phase() == GamePhase::GameOver) {
        return result;
    }

    const int targetCont = chooseTargetContinent(engine, playerId);

    switch (engine.phase()) {
    case GamePhase::ClaimCountries: {
        const int targetCountry = chooseClaimCountry(engine, playerId, targetCont);
        if (targetCountry >= 0 && engine.claimCountry(playerId, targetCountry)) {
            result.action = AiActionType::ClaimedCountry;
            result.toCountryIndex = targetCountry;
            result.armyCount = 1;
        }
        return result;
    }

    case GamePhase::InitialDistribution:
    case GamePhase::DistributeArmies: {
        const std::uint32_t avail = engine.players()[static_cast<std::size_t>(playerId)].availableArmies;
        if (avail == 0) {
            return result;
        }
        const int targetCountry = choosePlacementCountry(engine, playerId, targetCont);
        if (targetCountry < 0) {
            return result;
        }
        const std::uint32_t batch = std::min(avail, std::max(1u, (avail + 2u) / 3u));
        if (engine.placeArmies(playerId, targetCountry, batch)) {
            result.action = AiActionType::PlacedArmies;
            result.toCountryIndex = targetCountry;
            result.armyCount = batch;
        }
        return result;
    }

    case GamePhase::Invade: {
        const int fromIdx = engine.pendingInvasionFrom();
        const int toIdx = engine.pendingInvasionTo();
        const std::uint32_t moveCount = chooseInvasionAmount(engine, playerId);
        if (engine.invade(moveCount)) {
            result.action = AiActionType::Invaded;
            result.fromCountryIndex = fromIdx;
            result.toCountryIndex = toIdx;
            result.armyCount = moveCount;
        }
        return result;
    }

    case GamePhase::SelectAttack: {
        int fromIdx = -1;
        int toIdx = -1;
        if (chooseBestAttack(engine, playerId, targetCont, fromIdx, toIdx)) {
            const auto fromArmies = engine.countries()[static_cast<std::size_t>(fromIdx)].armies;
            const auto toArmies = engine.countries()[static_cast<std::size_t>(toIdx)].armies;
            const unsigned int atkDice = std::min(3u, fromArmies - 1);
            const unsigned int defDice = chooseDefenseDice(toArmies);

            result.attackOutcome = engine.attack(fromIdx, toIdx, atkDice, defDice);
            if (result.attackOutcome.valid) {
                result.action = AiActionType::Attacked;
                result.fromCountryIndex = fromIdx;
                result.toCountryIndex = toIdx;
                return result;
            }
        }

        // No favorable attacks left: fortify from interior to front line if possible
        std::uint32_t shiftCount = 0;
        if (chooseFortificationShift(engine, playerId, fromIdx, toIdx, shiftCount)) {
            if (engine.shift(fromIdx, toIdx, shiftCount)) {
                result.action = AiActionType::Shifted;
                result.fromCountryIndex = fromIdx;
                result.toCountryIndex = toIdx;
                result.armyCount = shiftCount;
                return result;
            }
        }

        if (engine.endTurn()) {
            result.action = AiActionType::EndedTurn;
        }
        return result;
    }

    case GamePhase::Setup:
    case GamePhase::GameOver:
        return result;
    }

    return result;
}

int AiController::playTurn(GameEngine& engine, int maxSteps)
{
    const int startPlayer = engine.currentPlayerId();
    const GamePhase startPhase = engine.phase();
    int steps = 0;

    while (steps < maxSteps
        && engine.phase() != GamePhase::Setup
        && engine.phase() != GamePhase::GameOver
        && engine.currentPlayerId() == startPlayer) {
        auto res = step(engine);
        if (res.action == AiActionType::None) {
            break;
        }
        ++steps;
        if (res.action == AiActionType::EndedTurn) {
            break;
        }
        // In InitialDistribution, stop once we finished placing for this player
        // and transitioned to SelectAttack for player 0 (when startPlayer == 0).
        if (startPhase == GamePhase::InitialDistribution && engine.phase() == GamePhase::SelectAttack) {
            break;
        }
    }
    return steps;
}

} // namespace ksirk::core
