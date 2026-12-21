#pragma once

#include "ksirk_core/dice.hpp"
#include "ksirk_core/world_definition.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ksirk::core {

enum class GamePhase {
    Setup = 0,
    InitialDistribution = 1,
    DistributeArmies = 2,
    SelectAttack = 3,
    Invade = 4,
    GameOver = 5,
    ClaimCountries = 6,
};

struct PlayerConfig {
    std::string name;
    std::string nationality;
    bool isAI = false;
};

struct AssignedGoal {
    GoalDef definition;
    int targetPlayerId = -1; // Used when definition.type == GoalType::EliminatePlayer
};

struct PlayerState {
    int id = -1;
    std::string name;
    std::string nationality;
    bool isAI = false;
    bool alive = true;
    int eliminatedByPlayerId = -1;
    std::uint32_t availableArmies = 0;
    AssignedGoal goal;
};

struct CountryState {
    int countryIndex = -1;
    int ownerPlayerId = -1;
    std::uint32_t armies = 0;
};

struct AttackOutcome {
    bool valid = false;
    std::string error;
    CombatResult combat;
    int fromCountryIndex = -1;
    int toCountryIndex = -1;
    int eliminatedPlayerId = -1;
    bool gameOver = false;
    int winnerPlayerId = -1;
};

class IGameObserver {
public:
    virtual ~IGameObserver() = default;
    virtual void onPhaseChanged(GamePhase /*newPhase*/, int /*currentPlayerId*/) {}
    virtual void onArmiesChanged(int /*countryIndex*/, int /*ownerPlayerId*/, std::uint32_t /*armies*/) {}
    virtual void onCombatResolved(const AttackOutcome& /*outcome*/) {}
    virtual void onPlayerEliminated(int /*playerId*/, int /*byPlayerId*/) {}
    virtual void onGameOver(int /*winnerPlayerId*/) {}
};

class GameEngine {
public:
    GameEngine() = default;

    void setObserver(IGameObserver* observer) { m_observer = observer; }

    // Initialize a new game on the given WorldDefinition.
    // If claimCountriesManually is true, starts in GamePhase::ClaimCountries so
    // players pick their starting territories turn-by-turn before deploying remaining armies.
    bool startNewGame(
        WorldDefinition world,
        const std::vector<PlayerConfig>& players,
        bool useGoals = true,
        std::optional<std::uint32_t> seed = std::nullopt,
        bool claimCountriesManually = false);

    // State accessors
    const WorldDefinition& world() const { return m_world; }
    GamePhase phase() const { return m_phase; }
    int currentPlayerId() const { return m_currentPlayerId; }
    int winnerPlayerId() const { return m_winnerPlayerId; }
    int turnNumber() const { return m_turnNumber; }

    const std::vector<PlayerState>& players() const { return m_players; }
    const std::vector<CountryState>& countries() const { return m_countries; }

    int pendingInvasionFrom() const { return m_invasionFrom; }
    int pendingInvasionTo() const { return m_invasionTo; }
    std::uint32_t minInvasionArmies() const { return m_minInvasionArmies; }
    std::uint32_t maxInvasionArmies() const;
    bool useGoals() const { return m_useGoals; }
    bool shiftedThisTurn() const { return m_shiftedThisTurn; }

    struct Snapshot {
        GamePhase phase = GamePhase::Setup;
        int currentPlayerId = -1;
        int winnerPlayerId = -1;
        int turnNumber = 0;
        bool useGoals = true;
        bool shiftedThisTurn = false;
        int invasionFrom = -1;
        int invasionTo = -1;
        std::uint32_t minInvasionArmies = 1;
        std::vector<PlayerState> players;
        std::vector<CountryState> countries;
    };

    Snapshot exportSnapshot() const;
    bool restoreSnapshot(
        WorldDefinition world,
        const Snapshot& snapshot,
        std::optional<std::uint32_t> seed = std::nullopt);

    // Queries
    std::uint32_t countOwnedCountries(int playerId) const;
    std::uint32_t countUnclaimedCountries() const;
    std::optional<int> continentOwner(int continentIndex) const;
    std::uint32_t computeReinforcements(int playerId) const;
    bool areNeighbours(int countryA, int countryB) const;
    bool canAttack(int fromCountryIndex, int toCountryIndex) const;
    bool canShift(int fromCountryIndex, int toCountryIndex) const;
    bool checkGoalReached(int playerId) const;

    // Actions
    bool claimCountry(int playerId, int countryIndex);
    bool placeArmies(int playerId, int countryIndex, std::uint32_t count, bool autoAdvance = true);
    bool removePlacedArmies(int playerId, int countryIndex, std::uint32_t count);
    bool finishPlacement(int playerId);
    std::uint32_t placedThisRound(int countryIndex) const;
    AttackOutcome attack(
        int fromCountryIndex,
        int toCountryIndex,
        unsigned int attackDiceCount,
        unsigned int defendDiceCount);
    bool invade(std::uint32_t armiesToMove);
    bool shift(int fromCountryIndex, int toCountryIndex, std::uint32_t count);
    bool endTurn();

private:
    bool isValidPlayer(int playerId) const;
    bool isValidCountry(int countryIndex) const;
    int findNextAlivePlayer(int afterPlayerId) const;
    void setPhase(GamePhase newPhase);
    void finishWithWinner(int winnerId);

    WorldDefinition m_world;
    std::vector<PlayerState> m_players;
    std::vector<CountryState> m_countries;
    std::vector<std::uint32_t> m_placedThisRound;
    Dice m_dice;
    IGameObserver* m_observer = nullptr;

    GamePhase m_phase = GamePhase::Setup;
    int m_currentPlayerId = -1;
    int m_winnerPlayerId = -1;
    int m_turnNumber = 0;
    bool m_useGoals = true;
    bool m_shiftedThisTurn = false;

    int m_invasionFrom = -1;
    int m_invasionTo = -1;
    std::uint32_t m_minInvasionArmies = 1;
};

} // namespace ksirk::core
