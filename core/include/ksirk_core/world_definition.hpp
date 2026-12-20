#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace ksirk::core {

struct Point2D {
    double x = 0.0;
    double y = 0.0;
};

struct CountryDef {
    int id = -1;
    std::string name;
    Point2D flagPoint;
    Point2D centralPoint;
    Point2D infantryPoint;
    Point2D cavalryPoint;
    Point2D cannonPoint;
    Point2D anchorPoint;
    std::vector<std::string> neighbourNames;
    std::vector<int> neighbourIndices; // Resolved indices into WorldDefinition::countries
};

struct ContinentDef {
    int id = -1;
    std::string name;
    int bonus = 0;
    std::vector<std::string> countryNames;
    std::vector<int> countryIndices; // Resolved indices into WorldDefinition::countries
};

struct NationalityDef {
    std::string name;
    std::string flagId;
    std::string leaderName;
};

enum class GoalType {
    WorldDomination,
    Countries,
    Continents,
    EliminatePlayer,
};

struct GoalDef {
    std::string key;
    GoalType type = GoalType::WorldDomination;
    std::string description;
    std::uint32_t nbCountries = 0;
    std::uint32_t nbArmiesByCountry = 0;
    std::uint32_t nbCountriesFallback = 0;
    std::vector<std::string> continents; // "*" denotes any extra continent
};

struct SpriteSheetDef {
    std::string id;
    int width = 0;
    int height = 0;
    int frames = 1;
    int versions = 1;
};

struct WorldDefinition {
    std::string name;
    std::string description;
    std::string formatVersion;
    std::string skinPath;
    std::string poolSvgRelativePath;
    std::string mapMaskRelativePath;
    int width = 1024;
    int height = 768;
    int fightersFlagYDiff = 0;
    int widthBetweenFlagAndFighter = 32;

    std::vector<CountryDef> countries;
    std::vector<ContinentDef> continents;
    std::vector<NationalityDef> nationalities;
    std::vector<GoalDef> goals;
    std::unordered_map<std::string, SpriteSheetDef> sprites;

    std::optional<int> findCountryIndex(const std::string& countryName) const;
    std::optional<int> findContinentIndex(const std::string& continentName) const;
};

struct WorldLoadResult {
    bool ok = false;
    std::string error;
    WorldDefinition world;
};

// Load a KsirK skin's world.desktop INI file without any Qt/KDE dependencies.
WorldLoadResult loadWorldDefinition(const std::filesystem::path& worldDesktopPath);

} // namespace ksirk::core
