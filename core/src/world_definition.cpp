#include "ksirk_core/world_definition.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace ksirk::core {

namespace {

std::string trim(std::string_view sv)
{
    std::size_t start = 0;
    while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) {
        ++start;
    }
    std::size_t end = sv.size();
    while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) {
        --end;
    }
    return std::string(sv.substr(start, end - start));
}

std::vector<std::string> splitCsv(const std::string& value)
{
    std::vector<std::string> out;
    std::stringstream ss(value);
    std::string item;
    while (std::getline(ss, item, ',')) {
        std::string t = trim(item);
        if (!t.empty()) {
            out.push_back(std::move(t));
        }
    }
    return out;
}

Point2D parsePoint(const std::string& value)
{
    Point2D pt;
    auto comma = value.find(',');
    if (comma == std::string::npos) {
        return pt;
    }
    try {
        pt.x = std::stod(trim(std::string_view(value).substr(0, comma)));
        pt.y = std::stod(trim(std::string_view(value).substr(comma + 1)));
    } catch (...) {
    }
    return pt;
}

int parseInt(const std::string& value, int fallback = 0)
{
    try {
        return std::stoi(trim(value));
    } catch (...) {
        return fallback;
    }
}

using IniMap = std::unordered_map<std::string, std::unordered_map<std::string, std::string>>;

IniMap parseIni(std::istream& in)
{
    IniMap sections;
    std::string currentSection;
    std::string line;

    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        std::string t = trim(line);
        if (t.empty() || t[0] == '#' || t[0] == ';') {
            continue;
        }
        if (t.front() == '[' && t.back() == ']') {
            currentSection = trim(std::string_view(t).substr(1, t.size() - 2));
            continue;
        }
        auto eq = t.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = trim(std::string_view(t).substr(0, eq));
        std::string val = trim(std::string_view(t).substr(eq + 1));
        sections[currentSection][std::move(key)] = std::move(val);
    }
    return sections;
}

std::string getKey(const IniMap& ini, const std::string& section, const std::string& key, const std::string& fallback = {})
{
    auto sit = ini.find(section);
    if (sit == ini.end()) {
        return fallback;
    }
    auto kit = sit->second.find(key);
    if (kit == sit->second.end()) {
        return fallback;
    }
    return kit->second;
}

} // namespace

std::optional<int> WorldDefinition::findCountryIndex(const std::string& countryName) const
{
    for (std::size_t i = 0; i < countries.size(); ++i) {
        if (countries[i].name == countryName) {
            return static_cast<int>(i);
        }
    }
    return std::nullopt;
}

std::optional<int> WorldDefinition::findContinentIndex(const std::string& continentName) const
{
    for (std::size_t i = 0; i < continents.size(); ++i) {
        if (continents[i].name == continentName) {
            return static_cast<int>(i);
        }
    }
    return std::nullopt;
}

WorldLoadResult loadWorldDefinition(const std::filesystem::path& worldDesktopPath)
{
    WorldLoadResult result;
    std::ifstream file(worldDesktopPath);
    if (!file.is_open()) {
        result.error = "Unable to open world definition file: " + worldDesktopPath.string();
        return result;
    }

    const IniMap ini = parseIni(file);
    if (ini.find("onu") == ini.end()) {
        result.error = "Missing [onu] section in " + worldDesktopPath.string();
        return result;
    }

    WorldDefinition& w = result.world;
    w.name = getKey(ini, "onu", "name");
    w.description = getKey(ini, "onu", "desc");
    w.formatVersion = getKey(ini, "onu", "format-version");
    w.skinPath = getKey(ini, "onu", "skinpath");
    w.poolSvgRelativePath = getKey(ini, "onu", "pool");
    w.mapMaskRelativePath = getKey(ini, "onu", "map-mask");
    w.width = parseInt(getKey(ini, "onu", "width"), 1024);
    w.height = parseInt(getKey(ini, "onu", "height"), 768);
    w.fightersFlagYDiff = parseInt(getKey(ini, "onu", "fighters-flag-y-diff"), 0);
    w.widthBetweenFlagAndFighter = parseInt(getKey(ini, "onu", "width-between-flag-and-fighter"), 32);

    // Countries
    const auto countryNames = splitCsv(getKey(ini, "onu", "countries"));
    w.countries.reserve(countryNames.size());
    std::unordered_map<std::string, int> countryNameToIdx;
    for (const auto& cname : countryNames) {
        CountryDef c;
        c.name = cname;
        c.id = parseInt(getKey(ini, cname, "id"), static_cast<int>(w.countries.size()));
        c.flagPoint = parsePoint(getKey(ini, cname, "flag-point"));
        c.centralPoint = parsePoint(getKey(ini, cname, "central-point"));
        c.infantryPoint = parsePoint(getKey(ini, cname, "infantry-point"));
        c.cavalryPoint = parsePoint(getKey(ini, cname, "cavalry-point"));
        c.cannonPoint = parsePoint(getKey(ini, cname, "cannon-point"));
        c.anchorPoint = parsePoint(getKey(ini, cname, "anchor-point"));
        c.neighbourNames = splitCsv(getKey(ini, cname, "neighbours"));
        countryNameToIdx[cname] = static_cast<int>(w.countries.size());
        w.countries.push_back(std::move(c));
    }

    // Resolve country neighbour indices
    for (auto& c : w.countries) {
        c.neighbourIndices.reserve(c.neighbourNames.size());
        for (const auto& nb : c.neighbourNames) {
            auto it = countryNameToIdx.find(nb);
            if (it != countryNameToIdx.end()) {
                c.neighbourIndices.push_back(it->second);
            }
        }
    }

    // Continents
    const auto continentNames = splitCsv(getKey(ini, "onu", "continents"));
    w.continents.reserve(continentNames.size());
    for (const auto& contName : continentNames) {
        ContinentDef cont;
        cont.name = contName;
        cont.id = parseInt(getKey(ini, contName, "id"), static_cast<int>(w.continents.size()));
        cont.bonus = parseInt(getKey(ini, contName, "bonus"), 0);
        cont.countryNames = splitCsv(getKey(ini, contName, "continent-countries"));
        for (const auto& cname : cont.countryNames) {
            auto it = countryNameToIdx.find(cname);
            if (it != countryNameToIdx.end()) {
                cont.countryIndices.push_back(it->second);
            }
        }
        w.continents.push_back(std::move(cont));
    }

    // Nationalities
    const auto natNames = splitCsv(getKey(ini, "onu", "nationalities"));
    w.nationalities.reserve(natNames.size());
    for (const auto& nname : natNames) {
        NationalityDef nat;
        nat.name = nname;
        nat.flagId = getKey(ini, nname, "flag");
        nat.leaderName = getKey(ini, nname, "leader");
        w.nationalities.push_back(std::move(nat));
    }

    // Goals
    const auto goalKeys = splitCsv(getKey(ini, "onu", "goals"));
    w.goals.reserve(goalKeys.size());
    for (const auto& gkey : goalKeys) {
        GoalDef g;
        g.key = gkey;
        g.description = getKey(ini, gkey, "desc");
        const std::string typeStr = getKey(ini, gkey, "type");
        if (typeStr == "countries") {
            g.type = GoalType::Countries;
            g.nbCountries = static_cast<std::uint32_t>(parseInt(getKey(ini, gkey, "nbCountries"), 0));
            g.nbArmiesByCountry = static_cast<std::uint32_t>(parseInt(getKey(ini, gkey, "nbArmiesByCountry"), 0));
        } else if (typeStr == "continents") {
            g.type = GoalType::Continents;
            g.continents = splitCsv(getKey(ini, gkey, "continents"));
        } else if (typeStr == "player") {
            g.type = GoalType::EliminatePlayer;
            g.nbCountriesFallback = static_cast<std::uint32_t>(parseInt(getKey(ini, gkey, "nbCountriesFallback"), 24));
        } else {
            g.type = GoalType::WorldDomination;
        }
        w.goals.push_back(std::move(g));
    }

    // Sprite metadata
    for (const char* spriteName : {"flag", "infantry", "cavalry", "cannon", "firing", "exploding"}) {
        if (ini.find(spriteName) != ini.end()) {
            SpriteSheetDef s;
            s.id = getKey(ini, spriteName, "id", spriteName);
            s.width = parseInt(getKey(ini, spriteName, "width"), 0);
            s.height = parseInt(getKey(ini, spriteName, "height"), 0);
            s.frames = parseInt(getKey(ini, spriteName, "frames"), 1);
            s.versions = parseInt(getKey(ini, spriteName, "versions"), 1);
            w.sprites[spriteName] = std::move(s);
        }
    }

    result.ok = true;
    return result;
}

} // namespace ksirk::core
