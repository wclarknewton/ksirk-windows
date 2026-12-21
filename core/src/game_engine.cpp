#include "ksirk_core/game_engine.hpp"

#include <algorithm>
#include <numeric>
#include <random>

namespace ksirk::core {

bool GameEngine::isValidPlayer(int playerId) const
{
    return playerId >= 0 && static_cast<std::size_t>(playerId) < m_players.size();
}

bool GameEngine::isValidCountry(int countryIndex) const
{
    return countryIndex >= 0 && static_cast<std::size_t>(countryIndex) < m_countries.size();
}

void GameEngine::setPhase(GamePhase newPhase)
{
    m_phase = newPhase;
    if (m_observer) {
        m_observer->onPhaseChanged(m_phase, m_currentPlayerId);
    }
}

void GameEngine::finishWithWinner(int winnerId)
{
    m_winnerPlayerId = winnerId;
    m_invasionFrom = -1;
    m_invasionTo = -1;
    setPhase(GamePhase::GameOver);
    if (m_observer) {
        m_observer->onGameOver(winnerId);
    }
}

bool GameEngine::startNewGame(
    WorldDefinition world,
    const std::vector<PlayerConfig>& players,
    bool useGoals,
    std::optional<std::uint32_t> seed,
    bool claimCountriesManually)
{
    if (world.countries.empty() || players.size() < 2) {
        return false;
    }

    m_world = std::move(world);
    m_useGoals = useGoals;
    m_winnerPlayerId = -1;
    m_turnNumber = 1;
    m_shiftedThisTurn = false;
    m_invasionFrom = -1;
    m_invasionTo = -1;
    m_minInvasionArmies = 1;

    std::uint32_t actualSeed = seed.value_or(std::random_device{}());
    m_dice = Dice(actualSeed);
    std::mt19937 shuffleRng(actualSeed ^ 0x9E3779B9u);

    m_players.clear();
    m_players.reserve(players.size());
    for (std::size_t i = 0; i < players.size(); ++i) {
        PlayerState ps;
        ps.id = static_cast<int>(i);
        ps.name = players[i].name;
        ps.nationality = players[i].nationality;
        ps.isAI = players[i].isAI;
        ps.alive = true;
        m_players.push_back(std::move(ps));
    }

    const std::size_t nCountries = m_world.countries.size();
    m_countries.resize(nCountries);
    m_placedThisRound.assign(nCountries, 0u);

    // KsirK's exact initial army pool (kgamewin.cpp:1233):
    //   initialTotal = floor(nbCountries * 2.5 / nbPlayers)
    const auto initialTotal = static_cast<std::uint32_t>(
        (static_cast<double>(nCountries) * 2.5) / static_cast<double>(m_players.size()));

    if (claimCountriesManually) {
        for (std::size_t i = 0; i < nCountries; ++i) {
            m_countries[i].countryIndex = static_cast<int>(i);
            m_countries[i].ownerPlayerId = -1;
            m_countries[i].armies = 0;
        }
        const std::uint32_t minForClaims = static_cast<std::uint32_t>((nCountries + m_players.size() - 1) / m_players.size()) + 3u;
        const std::uint32_t pool = std::max(initialTotal, minForClaims);
        for (auto& p : m_players) {
            p.availableArmies = pool;
        }
    } else {
        // Assign countries round-robin in random order, 1 initial army per country.
        std::vector<int> countryOrder(nCountries);
        std::iota(countryOrder.begin(), countryOrder.end(), 0);
        std::shuffle(countryOrder.begin(), countryOrder.end(), shuffleRng);

        for (std::size_t i = 0; i < nCountries; ++i) {
            const int cIdx = countryOrder[i];
            const int owner = static_cast<int>(i % m_players.size());
            m_countries[cIdx].countryIndex = cIdx;
            m_countries[cIdx].ownerPlayerId = owner;
            m_countries[cIdx].armies = 1;
        }

        // Subtract 1 army per already-owned country (gameautomaton.cpp:1803)
        for (auto& p : m_players) {
            const std::uint32_t owned = countOwnedCountries(p.id);
            p.availableArmies = (initialTotal > owned) ? (initialTotal - owned) : 3u;
        }
    }

    // Assign goals if enabled and world defines goals.
    if (m_useGoals && !m_world.goals.empty()) {
        std::vector<int> goalOrder(m_world.goals.size());
        std::iota(goalOrder.begin(), goalOrder.end(), 0);
        std::shuffle(goalOrder.begin(), goalOrder.end(), shuffleRng);

        for (std::size_t i = 0; i < m_players.size(); ++i) {
            const GoalDef& g = m_world.goals[goalOrder[i % goalOrder.size()]];
            AssignedGoal ag;
            ag.definition = g;
            if (g.type == GoalType::EliminatePlayer) {
                // Pick a target player different from self.
                ag.targetPlayerId = static_cast<int>((i + 1) % m_players.size());
            }
            m_players[i].goal = std::move(ag);
        }
    } else {
        for (auto& p : m_players) {
            p.goal.definition.type = GoalType::WorldDomination;
            p.goal.targetPlayerId = -1;
        }
    }

    m_currentPlayerId = 0;
    setPhase(claimCountriesManually ? GamePhase::ClaimCountries : GamePhase::InitialDistribution);
    return true;
}

std::uint32_t GameEngine::countOwnedCountries(int playerId) const
{
    std::uint32_t count = 0;
    for (const auto& c : m_countries) {
        if (c.ownerPlayerId == playerId) {
            ++count;
        }
    }
    return count;
}

std::uint32_t GameEngine::countUnclaimedCountries() const
{
    std::uint32_t count = 0;
    for (const auto& c : m_countries) {
        if (c.ownerPlayerId < 0) {
            ++count;
        }
    }
    return count;
}

std::optional<int> GameEngine::continentOwner(int continentIndex) const
{
    if (continentIndex < 0 || static_cast<std::size_t>(continentIndex) >= m_world.continents.size()) {
        return std::nullopt;
    }
    const auto& cont = m_world.continents[continentIndex];
    if (cont.countryIndices.empty()) {
        return std::nullopt;
    }
    const int firstOwner = m_countries[cont.countryIndices[0]].ownerPlayerId;
    if (firstOwner < 0) {
        return std::nullopt;
    }
    for (int cIdx : cont.countryIndices) {
        if (m_countries[cIdx].ownerPlayerId != firstOwner) {
            return std::nullopt;
        }
    }
    return firstOwner;
}

std::uint32_t GameEngine::computeReinforcements(int playerId) const
{
    if (!isValidPlayer(playerId)) {
        return 0;
    }
    const std::uint32_t owned = countOwnedCountries(playerId);
    std::uint32_t armies = (owned / 3) < 3 ? 3u : (owned / 3);

    for (std::size_t i = 0; i < m_world.continents.size(); ++i) {
        auto owner = continentOwner(static_cast<int>(i));
        if (owner.has_value() && *owner == playerId && m_world.continents[i].bonus > 0) {
            armies += static_cast<std::uint32_t>(m_world.continents[i].bonus);
        }
    }
    return armies;
}

bool GameEngine::areNeighbours(int countryA, int countryB) const
{
    if (!isValidCountry(countryA) || !isValidCountry(countryB)) {
        return false;
    }
    const auto& nbs = m_world.countries[countryA].neighbourIndices;
    return std::find(nbs.begin(), nbs.end(), countryB) != nbs.end();
}

bool GameEngine::canAttack(int fromCountryIndex, int toCountryIndex) const
{
    if (m_phase != GamePhase::SelectAttack) {
        return false;
    }
    if (!isValidCountry(fromCountryIndex) || !isValidCountry(toCountryIndex)) {
        return false;
    }
    const auto& from = m_countries[fromCountryIndex];
    const auto& to = m_countries[toCountryIndex];
    return from.ownerPlayerId == m_currentPlayerId
        && to.ownerPlayerId != m_currentPlayerId
        && from.armies >= 2
        && areNeighbours(fromCountryIndex, toCountryIndex);
}

bool GameEngine::canShift(int fromCountryIndex, int toCountryIndex) const
{
    if (m_phase != GamePhase::SelectAttack || m_shiftedThisTurn) {
        return false;
    }
    if (!isValidCountry(fromCountryIndex) || !isValidCountry(toCountryIndex)) {
        return false;
    }
    const auto& from = m_countries[fromCountryIndex];
    const auto& to = m_countries[toCountryIndex];
    return from.ownerPlayerId == m_currentPlayerId
        && to.ownerPlayerId == m_currentPlayerId
        && from.armies >= 2
        && areNeighbours(fromCountryIndex, toCountryIndex);
}

std::uint32_t GameEngine::maxInvasionArmies() const
{
    if (m_phase != GamePhase::Invade || !isValidCountry(m_invasionFrom)) {
        return 0;
    }
    const std::uint32_t available = m_countries[m_invasionFrom].armies;
    return available > 1 ? (available - 1) : 0;
}

bool GameEngine::checkGoalReached(int playerId) const
{
    if (!isValidPlayer(playerId) || !m_players[playerId].alive) {
        return false;
    }
    const auto& player = m_players[playerId];
    const auto& g = player.goal.definition;

    switch (g.type) {
    case GoalType::WorldDomination:
        return countOwnedCountries(playerId) == m_countries.size();

    case GoalType::Countries: {
        std::uint32_t qualifying = 0;
        for (const auto& c : m_countries) {
            if (c.ownerPlayerId == playerId && c.armies >= g.nbArmiesByCountry) {
                ++qualifying;
            }
        }
        return qualifying >= g.nbCountries;
    }

    case GoalType::Continents: {
        bool requiresWildcard = false;
        for (const auto& reqName : g.continents) {
            if (reqName == "*") {
                requiresWildcard = true;
                continue;
            }
            auto cIdx = m_world.findContinentIndex(reqName);
            if (!cIdx.has_value()) {
                return false;
            }
            auto owner = continentOwner(*cIdx);
            if (!owner.has_value() || *owner != playerId) {
                return false;
            }
        }
        if (!requiresWildcard) {
            return true;
        }
        for (std::size_t i = 0; i < m_world.continents.size(); ++i) {
            const auto& name = m_world.continents[i].name;
            const bool alreadyListed =
                std::find(g.continents.begin(), g.continents.end(), name) != g.continents.end();
            if (!alreadyListed) {
                auto owner = continentOwner(static_cast<int>(i));
                if (owner.has_value() && *owner == playerId) {
                    return true;
                }
            }
        }
        return false;
    }

    case GoalType::EliminatePlayer: {
        const int targetId = player.goal.targetPlayerId;
        if (!isValidPlayer(targetId) || targetId == playerId) {
            return countOwnedCountries(playerId) >= g.nbCountriesFallback;
        }
        const auto& target = m_players[targetId];
        if (!target.alive) {
            if (target.eliminatedByPlayerId == playerId) {
                return true;
            }
            return countOwnedCountries(playerId) >= g.nbCountriesFallback;
        }
        return false;
    }
    }
    return false;
}

bool GameEngine::claimCountry(int playerId, int countryIndex)
{
    if (m_phase != GamePhase::ClaimCountries) {
        return false;
    }
    if (playerId != m_currentPlayerId || !isValidCountry(countryIndex)) {
        return false;
    }
    auto& country = m_countries[countryIndex];
    if (country.ownerPlayerId >= 0) {
        return false;
    }

    auto& player = m_players[playerId];
    country.ownerPlayerId = playerId;
    country.armies = 1;
    if (player.availableArmies > 0) {
        --player.availableArmies;
    }

    if (m_observer) {
        m_observer->onArmiesChanged(countryIndex, country.ownerPlayerId, country.armies);
    }

    if (countUnclaimedCountries() == 0) {
        // All countries claimed! Find first player with remaining initial armies.
        int firstDeploy = -1;
        for (std::size_t i = 0; i < m_players.size(); ++i) {
            if (m_players[i].availableArmies > 0) {
                firstDeploy = static_cast<int>(i);
                break;
            }
        }
        if (firstDeploy >= 0) {
            m_currentPlayerId = firstDeploy;
            m_placedThisRound.assign(m_countries.size(), 0u);
            setPhase(GamePhase::InitialDistribution);
        } else {
            m_currentPlayerId = 0;
            setPhase(GamePhase::SelectAttack);
        }
    } else {
        m_currentPlayerId = static_cast<int>((m_currentPlayerId + 1) % m_players.size());
        setPhase(GamePhase::ClaimCountries);
    }
    return true;
}

std::uint32_t GameEngine::placedThisRound(int countryIndex) const
{
    if (!isValidCountry(countryIndex)
        || static_cast<std::size_t>(countryIndex) >= m_placedThisRound.size()) {
        return 0;
    }
    return m_placedThisRound[static_cast<std::size_t>(countryIndex)];
}

bool GameEngine::placeArmies(int playerId, int countryIndex, std::uint32_t count, bool autoAdvance)
{
    if (m_phase != GamePhase::InitialDistribution && m_phase != GamePhase::DistributeArmies) {
        return false;
    }
    if (playerId != m_currentPlayerId || !isValidCountry(countryIndex) || count == 0) {
        return false;
    }
    auto& player = m_players[playerId];
    auto& country = m_countries[countryIndex];

    if (country.ownerPlayerId != playerId || count > player.availableArmies) {
        return false;
    }

    country.armies += count;
    player.availableArmies -= count;
    if (m_placedThisRound.size() == m_countries.size()) {
        m_placedThisRound[static_cast<std::size_t>(countryIndex)] += count;
    }

    if (m_observer) {
        m_observer->onArmiesChanged(countryIndex, country.ownerPlayerId, country.armies);
    }

    if (autoAdvance && player.availableArmies == 0) {
        finishPlacement(playerId);
    }

    return true;
}

bool GameEngine::removePlacedArmies(int playerId, int countryIndex, std::uint32_t count)
{
    if (m_phase != GamePhase::InitialDistribution && m_phase != GamePhase::DistributeArmies) {
        return false;
    }
    if (playerId != m_currentPlayerId || !isValidCountry(countryIndex) || count == 0) {
        return false;
    }
    if (m_placedThisRound.size() != m_countries.size()) {
        return false;
    }
    auto& player = m_players[playerId];
    auto& country = m_countries[countryIndex];
    auto& placed = m_placedThisRound[static_cast<std::size_t>(countryIndex)];

    if (country.ownerPlayerId != playerId || count > placed || country.armies <= count) {
        return false;
    }

    country.armies -= count;
    placed -= count;
    player.availableArmies += count;

    if (m_observer) {
        m_observer->onArmiesChanged(countryIndex, country.ownerPlayerId, country.armies);
    }
    return true;
}

bool GameEngine::finishPlacement(int playerId)
{
    if (m_phase != GamePhase::InitialDistribution && m_phase != GamePhase::DistributeArmies) {
        return false;
    }
    if (playerId != m_currentPlayerId || !isValidPlayer(playerId)) {
        return false;
    }
    if (m_players[playerId].availableArmies != 0) {
        return false;
    }

    m_placedThisRound.assign(m_countries.size(), 0u);

    if (m_phase == GamePhase::InitialDistribution) {
        int nextPlayer = -1;
        for (std::size_t step = 1; step <= m_players.size(); ++step) {
            int candidate = static_cast<int>((m_currentPlayerId + step) % m_players.size());
            if (m_players[candidate].alive && m_players[candidate].availableArmies > 0) {
                nextPlayer = candidate;
                break;
            }
        }
        if (nextPlayer >= 0) {
            m_currentPlayerId = nextPlayer;
            setPhase(GamePhase::InitialDistribution);
        } else {
            m_currentPlayerId = 0;
            setPhase(GamePhase::SelectAttack);
        }
    } else {
        setPhase(GamePhase::SelectAttack);
    }
    return true;
}

AttackOutcome GameEngine::attack(
    int fromCountryIndex,
    int toCountryIndex,
    unsigned int attackDiceCount,
    unsigned int defendDiceCount)
{
    AttackOutcome outcome;
    outcome.fromCountryIndex = fromCountryIndex;
    outcome.toCountryIndex = toCountryIndex;

    if (!canAttack(fromCountryIndex, toCountryIndex)) {
        outcome.error = "Illegal attack";
        return outcome;
    }

    auto& from = m_countries[fromCountryIndex];
    auto& to = m_countries[toCountryIndex];

    const unsigned int maxAttack = std::min(3u, from.armies - 1);
    const unsigned int maxDefend = std::min(2u, to.armies);
    const unsigned int actualAttack = std::clamp(attackDiceCount, 1u, maxAttack);
    const unsigned int actualDefend = std::clamp(defendDiceCount, 1u, maxDefend);

    const int defenderId = to.ownerPlayerId;
    outcome.combat = m_dice.resolveCombat(actualAttack, actualDefend, to.armies);
    outcome.valid = true;

    from.armies = (from.armies > outcome.combat.attackerLosses)
        ? (from.armies - outcome.combat.attackerLosses)
        : 1u;
    to.armies = (to.armies > outcome.combat.defenderLosses)
        ? (to.armies - outcome.combat.defenderLosses)
        : 0u;

    if (m_observer) {
        m_observer->onArmiesChanged(fromCountryIndex, from.ownerPlayerId, from.armies);
        m_observer->onArmiesChanged(toCountryIndex, to.ownerPlayerId, to.armies);
    }

    if (outcome.combat.defenderConquered) {
        to.ownerPlayerId = m_currentPlayerId;
        m_invasionFrom = fromCountryIndex;
        m_invasionTo = toCountryIndex;
        m_minInvasionArmies = std::min(actualAttack, from.armies - 1);
        if (m_minInvasionArmies < 1 && from.armies > 1) {
            m_minInvasionArmies = 1;
        }

        // Check defender elimination
        if (isValidPlayer(defenderId) && countOwnedCountries(defenderId) == 0) {
            m_players[defenderId].alive = false;
            m_players[defenderId].eliminatedByPlayerId = m_currentPlayerId;
            outcome.eliminatedPlayerId = defenderId;
            if (m_observer) {
                m_observer->onPlayerEliminated(defenderId, m_currentPlayerId);
            }
        }

        // Check immediate victory (e.g., last enemy eliminated or continent/world conquered)
        if (checkGoalReached(m_currentPlayerId)) {
            outcome.gameOver = true;
            outcome.winnerPlayerId = m_currentPlayerId;
            if (m_observer) {
                m_observer->onCombatResolved(outcome);
            }
            finishWithWinner(m_currentPlayerId);
            return outcome;
        }

        if (m_observer) {
            m_observer->onCombatResolved(outcome);
        }
        setPhase(GamePhase::Invade);
        return outcome;
    }

    if (m_observer) {
        m_observer->onCombatResolved(outcome);
    }
    return outcome;
}

bool GameEngine::invade(std::uint32_t armiesToMove)
{
    if (m_phase != GamePhase::Invade) {
        return false;
    }
    if (!isValidCountry(m_invasionFrom) || !isValidCountry(m_invasionTo)) {
        return false;
    }

    const std::uint32_t maxMove = maxInvasionArmies();
    if (armiesToMove < m_minInvasionArmies || armiesToMove > maxMove) {
        return false;
    }

    auto& from = m_countries[m_invasionFrom];
    auto& to = m_countries[m_invasionTo];
    from.armies -= armiesToMove;
    to.armies += armiesToMove;

    const int fromIdx = m_invasionFrom;
    const int toIdx = m_invasionTo;
    m_invasionFrom = -1;
    m_invasionTo = -1;

    if (m_observer) {
        m_observer->onArmiesChanged(fromIdx, from.ownerPlayerId, from.armies);
        m_observer->onArmiesChanged(toIdx, to.ownerPlayerId, to.armies);
    }

    if (checkGoalReached(m_currentPlayerId)) {
        finishWithWinner(m_currentPlayerId);
        return true;
    }

    setPhase(GamePhase::SelectAttack);
    return true;
}

bool GameEngine::shift(int fromCountryIndex, int toCountryIndex, std::uint32_t count)
{
    if (!canShift(fromCountryIndex, toCountryIndex)) {
        return false;
    }
    auto& from = m_countries[fromCountryIndex];
    auto& to = m_countries[toCountryIndex];
    if (count == 0 || count >= from.armies) {
        return false;
    }

    from.armies -= count;
    to.armies += count;
    m_shiftedThisTurn = true;

    if (m_observer) {
        m_observer->onArmiesChanged(fromCountryIndex, from.ownerPlayerId, from.armies);
        m_observer->onArmiesChanged(toCountryIndex, to.ownerPlayerId, to.armies);
    }

    if (checkGoalReached(m_currentPlayerId)) {
        finishWithWinner(m_currentPlayerId);
    }
    return true;
}

int GameEngine::findNextAlivePlayer(int afterPlayerId) const
{
    if (m_players.empty()) {
        return -1;
    }
    for (std::size_t step = 1; step <= m_players.size(); ++step) {
        const int idx = static_cast<int>((afterPlayerId + step) % m_players.size());
        if (m_players[idx].alive) {
            return idx;
        }
    }
    return -1;
}

bool GameEngine::endTurn()
{
    if (m_phase != GamePhase::SelectAttack) {
        return false;
    }

    if (checkGoalReached(m_currentPlayerId)) {
        finishWithWinner(m_currentPlayerId);
        return true;
    }

    const int next = findNextAlivePlayer(m_currentPlayerId);
    if (next < 0) {
        return false;
    }

    if (next <= m_currentPlayerId) {
        ++m_turnNumber;
    }
    m_currentPlayerId = next;
    m_shiftedThisTurn = false;
    m_placedThisRound.assign(m_countries.size(), 0u);
    m_players[m_currentPlayerId].availableArmies = computeReinforcements(m_currentPlayerId);
    setPhase(GamePhase::DistributeArmies);
    return true;
}

GameEngine::Snapshot GameEngine::exportSnapshot() const
{
    Snapshot snap;
    snap.phase = m_phase;
    snap.currentPlayerId = m_currentPlayerId;
    snap.winnerPlayerId = m_winnerPlayerId;
    snap.turnNumber = m_turnNumber;
    snap.useGoals = m_useGoals;
    snap.shiftedThisTurn = m_shiftedThisTurn;
    snap.invasionFrom = m_invasionFrom;
    snap.invasionTo = m_invasionTo;
    snap.minInvasionArmies = m_minInvasionArmies;
    snap.players = m_players;
    snap.countries = m_countries;
    return snap;
}

bool GameEngine::restoreSnapshot(
    WorldDefinition world,
    const Snapshot& snapshot,
    std::optional<std::uint32_t> seed)
{
    if (world.countries.empty()
        || snapshot.countries.size() != world.countries.size()
        || snapshot.players.size() < 2) {
        return false;
    }

    for (std::size_t i = 0; i < snapshot.countries.size(); ++i) {
        const auto& c = snapshot.countries[i];
        if (c.countryIndex != static_cast<int>(i)) {
            return false;
        }
        const bool allowUnclaimed = (snapshot.phase == GamePhase::ClaimCountries);
        if ((!allowUnclaimed && c.ownerPlayerId < 0)
            || (c.ownerPlayerId >= 0 && static_cast<std::size_t>(c.ownerPlayerId) >= snapshot.players.size())) {
            return false;
        }
    }

    m_world = std::move(world);
    m_phase = snapshot.phase;
    m_currentPlayerId = snapshot.currentPlayerId;
    m_winnerPlayerId = snapshot.winnerPlayerId;
    m_turnNumber = snapshot.turnNumber;
    m_useGoals = snapshot.useGoals;
    m_shiftedThisTurn = snapshot.shiftedThisTurn;
    m_invasionFrom = snapshot.invasionFrom;
    m_invasionTo = snapshot.invasionTo;
    m_minInvasionArmies = snapshot.minInvasionArmies;
    m_players = snapshot.players;
    m_countries = snapshot.countries;
    m_placedThisRound.assign(m_countries.size(), 0u);

    if (seed.has_value()) {
        m_dice = Dice(*seed);
    }

    if (m_observer) {
        m_observer->onPhaseChanged(m_phase, m_currentPlayerId);
    }
    return true;
}

} // namespace ksirk::core
