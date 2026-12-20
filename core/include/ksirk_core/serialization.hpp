#pragma once

#include "ksirk_core/game_engine.hpp"

#include <filesystem>
#include <optional>
#include <string>

namespace ksirk::core {

struct SaveResult {
    bool ok = false;
    std::string error;
    std::string data;
};

struct LoadGameResult {
    bool ok = false;
    std::string error;
    std::string worldName;
    std::string skinPath;
    GameEngine::Snapshot snapshot;
};

// Serialize a GameEngine's complete state to a portable text format (ksirk-save-v1).
SaveResult serializeGame(const GameEngine& engine);

// Parse a serialized game string back into a Snapshot.
LoadGameResult deserializeGame(const std::string& data);

// Convenience file helpers.
SaveResult saveGameToFile(const GameEngine& engine, const std::filesystem::path& filePath);

LoadGameResult loadGameFromFile(
    GameEngine& engine,
    const WorldDefinition& world,
    const std::filesystem::path& filePath,
    std::optional<std::uint32_t> seed = std::nullopt);

} // namespace ksirk::core
