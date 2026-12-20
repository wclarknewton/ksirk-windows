#include "ksirk_core/serialization.hpp"

#include <fstream>
#include <sstream>
#include <unordered_map>

namespace ksirk::core {

namespace {

std::string escapeValue(const std::string& input)
{
    std::string out;
    out.reserve(input.size());
    for (char c : input) {
        if (c == '\\') {
            out += "\\\\";
        } else if (c == '\n') {
            out += "\\n";
        } else if (c == '\r') {
            out += "\\r";
        } else {
            out += c;
        }
    }
    return out;
}

std::string unescapeValue(const std::string& input)
{
    std::string out;
    out.reserve(input.size());
    for (std::size_t i = 0; i < input.size(); ++i) {
        if (input[i] == '\\' && i + 1 < input.size()) {
            char next = input[++i];
            if (next == 'n') {
                out += '\n';
            } else if (next == 'r') {
                out += '\r';
            } else {
                out += next;
            }
        } else {
            out += input[i];
        }
    }
    return out;
}

std::string joinCsv(const std::vector<std::string>& items)
{
    std::string out;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i > 0) {
            out += ',';
        }
        out += items[i];
    }
    return out;
}

std::vector<std::string> splitCsv(const std::string& value)
{
    std::vector<std::string> out;
    if (value.empty()) {
        return out;
    }
    std::stringstream ss(value);
    std::string item;
    while (std::getline(ss, item, ',')) {
        if (!item.empty()) {
            out.push_back(item);
        }
    }
    return out;
}

int parseInt(const std::string& s, int fallback = 0)
{
    try {
        return std::stoi(s);
    } catch (...) {
        return fallback;
    }
}

std::uint32_t parseUint(const std::string& s, std::uint32_t fallback = 0)
{
    try {
        unsigned long v = std::stoul(s);
        return static_cast<std::uint32_t>(v);
    } catch (...) {
        return fallback;
    }
}

using SectionMap = std::unordered_map<std::string, std::unordered_map<std::string, std::string>>;

SectionMap parseSections(const std::string& data)
{
    SectionMap sections;
    std::istringstream in(data);
    std::string currentSection;
    std::string line;

    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            currentSection = line.substr(1, line.size() - 2);
            continue;
        }
        auto eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = line.substr(0, eq);
        std::string val = unescapeValue(line.substr(eq + 1));
        sections[currentSection][std::move(key)] = std::move(val);
    }
    return sections;
}

std::string getField(
    const SectionMap& sections,
    const std::string& section,
    const std::string& key,
    const std::string& fallback = {})
{
    auto sit = sections.find(section);
    if (sit == sections.end()) {
        return fallback;
    }
    auto kit = sit->second.find(key);
    if (kit == sit->second.end()) {
        return fallback;
    }
    return kit->second;
}

} // namespace

SaveResult serializeGame(const GameEngine& engine)
{
    SaveResult res;
    const auto snap = engine.exportSnapshot();
    if (snap.players.empty() || snap.countries.empty()) {
        res.error = "Cannot serialize an uninitialized game";
        return res;
    }

    std::ostringstream out;
    out << "[meta]\n";
    out << "format=ksirk-save-v1\n";
    out << "worldName=" << escapeValue(engine.world().name) << "\n";
    out << "skinPath=" << escapeValue(engine.world().skinPath) << "\n";
    out << "phase=" << static_cast<int>(snap.phase) << "\n";
    out << "currentPlayerId=" << snap.currentPlayerId << "\n";
    out << "winnerPlayerId=" << snap.winnerPlayerId << "\n";
    out << "turnNumber=" << snap.turnNumber << "\n";
    out << "useGoals=" << (snap.useGoals ? 1 : 0) << "\n";
    out << "shiftedThisTurn=" << (snap.shiftedThisTurn ? 1 : 0) << "\n";
    out << "invasionFrom=" << snap.invasionFrom << "\n";
    out << "invasionTo=" << snap.invasionTo << "\n";
    out << "minInvasionArmies=" << snap.minInvasionArmies << "\n";
    out << "playerCount=" << snap.players.size() << "\n";
    out << "countryCount=" << snap.countries.size() << "\n\n";

    for (std::size_t i = 0; i < snap.players.size(); ++i) {
        const auto& p = snap.players[i];
        out << "[player." << i << "]\n";
        out << "id=" << p.id << "\n";
        out << "name=" << escapeValue(p.name) << "\n";
        out << "nationality=" << escapeValue(p.nationality) << "\n";
        out << "isAI=" << (p.isAI ? 1 : 0) << "\n";
        out << "alive=" << (p.alive ? 1 : 0) << "\n";
        out << "eliminatedByPlayerId=" << p.eliminatedByPlayerId << "\n";
        out << "availableArmies=" << p.availableArmies << "\n";
        out << "goalKey=" << escapeValue(p.goal.definition.key) << "\n";
        out << "goalType=" << static_cast<int>(p.goal.definition.type) << "\n";
        out << "goalDesc=" << escapeValue(p.goal.definition.description) << "\n";
        out << "goalNbCountries=" << p.goal.definition.nbCountries << "\n";
        out << "goalNbArmiesByCountry=" << p.goal.definition.nbArmiesByCountry << "\n";
        out << "goalNbCountriesFallback=" << p.goal.definition.nbCountriesFallback << "\n";
        out << "goalContinents=" << escapeValue(joinCsv(p.goal.definition.continents)) << "\n";
        out << "goalTargetPlayerId=" << p.goal.targetPlayerId << "\n\n";
    }

    out << "[countries]\n";
    for (const auto& c : snap.countries) {
        out << c.countryIndex << "=" << c.ownerPlayerId << "," << c.armies << "\n";
    }

    res.ok = true;
    res.data = out.str();
    return res;
}

LoadGameResult deserializeGame(const std::string& data)
{
    LoadGameResult res;
    const auto sections = parseSections(data);

    const std::string format = getField(sections, "meta", "format");
    if (format != "ksirk-save-v1") {
        res.error = "Unsupported or missing save format: '" + format + "'";
        return res;
    }

    res.worldName = getField(sections, "meta", "worldName");
    res.skinPath = getField(sections, "meta", "skinPath");

    auto& snap = res.snapshot;
    const int phaseInt = parseInt(getField(sections, "meta", "phase"), 0);
    if (phaseInt < static_cast<int>(GamePhase::Setup) || phaseInt > static_cast<int>(GamePhase::ClaimCountries)) {
        res.error = "Invalid phase value in save file";
        return res;
    }
    snap.phase = static_cast<GamePhase>(phaseInt);
    snap.currentPlayerId = parseInt(getField(sections, "meta", "currentPlayerId"), -1);
    snap.winnerPlayerId = parseInt(getField(sections, "meta", "winnerPlayerId"), -1);
    snap.turnNumber = parseInt(getField(sections, "meta", "turnNumber"), 0);
    snap.useGoals = parseInt(getField(sections, "meta", "useGoals"), 1) != 0;
    snap.shiftedThisTurn = parseInt(getField(sections, "meta", "shiftedThisTurn"), 0) != 0;
    snap.invasionFrom = parseInt(getField(sections, "meta", "invasionFrom"), -1);
    snap.invasionTo = parseInt(getField(sections, "meta", "invasionTo"), -1);
    snap.minInvasionArmies = parseUint(getField(sections, "meta", "minInvasionArmies"), 1);

    const int playerCount = parseInt(getField(sections, "meta", "playerCount"), 0);
    const int countryCount = parseInt(getField(sections, "meta", "countryCount"), 0);
    if (playerCount < 2 || countryCount <= 0) {
        res.error = "Invalid playerCount or countryCount in save file";
        return res;
    }

    snap.players.resize(static_cast<std::size_t>(playerCount));
    for (int i = 0; i < playerCount; ++i) {
        const std::string sec = "player." + std::to_string(i);
        if (sections.find(sec) == sections.end()) {
            res.error = "Missing section [" + sec + "]";
            return res;
        }
        auto& p = snap.players[static_cast<std::size_t>(i)];
        p.id = parseInt(getField(sections, sec, "id"), i);
        p.name = getField(sections, sec, "name");
        p.nationality = getField(sections, sec, "nationality");
        p.isAI = parseInt(getField(sections, sec, "isAI"), 0) != 0;
        p.alive = parseInt(getField(sections, sec, "alive"), 1) != 0;
        p.eliminatedByPlayerId = parseInt(getField(sections, sec, "eliminatedByPlayerId"), -1);
        p.availableArmies = parseUint(getField(sections, sec, "availableArmies"), 0);
        p.goal.definition.key = getField(sections, sec, "goalKey");
        const int gType = parseInt(getField(sections, sec, "goalType"), 0);
        p.goal.definition.type = (gType >= 0 && gType <= static_cast<int>(GoalType::EliminatePlayer))
            ? static_cast<GoalType>(gType)
            : GoalType::WorldDomination;
        p.goal.definition.description = getField(sections, sec, "goalDesc");
        p.goal.definition.nbCountries = parseUint(getField(sections, sec, "goalNbCountries"), 0);
        p.goal.definition.nbArmiesByCountry = parseUint(getField(sections, sec, "goalNbArmiesByCountry"), 0);
        p.goal.definition.nbCountriesFallback = parseUint(getField(sections, sec, "goalNbCountriesFallback"), 0);
        p.goal.definition.continents = splitCsv(getField(sections, sec, "goalContinents"));
        p.goal.targetPlayerId = parseInt(getField(sections, sec, "goalTargetPlayerId"), -1);
    }

    auto cit = sections.find("countries");
    if (cit == sections.end()) {
        res.error = "Missing [countries] section in save file";
        return res;
    }

    snap.countries.resize(static_cast<std::size_t>(countryCount));
    for (int i = 0; i < countryCount; ++i) {
        const std::string key = std::to_string(i);
        auto it = cit->second.find(key);
        if (it == cit->second.end()) {
            res.error = "Missing country entry " + key;
            return res;
        }
        auto comma = it->second.find(',');
        if (comma == std::string::npos) {
            res.error = "Malformed country entry " + key;
            return res;
        }
        auto& c = snap.countries[static_cast<std::size_t>(i)];
        c.countryIndex = i;
        c.ownerPlayerId = parseInt(it->second.substr(0, comma), -1);
        c.armies = parseUint(it->second.substr(comma + 1), 0);
    }

    res.ok = true;
    return res;
}

SaveResult saveGameToFile(const GameEngine& engine, const std::filesystem::path& filePath)
{
    auto res = serializeGame(engine);
    if (!res.ok) {
        return res;
    }
    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        res.ok = false;
        res.error = "Unable to open file for writing: " + filePath.string();
        return res;
    }
    out.write(res.data.data(), static_cast<std::streamsize>(res.data.size()));
    if (!out.good()) {
        res.ok = false;
        res.error = "Failed writing save file: " + filePath.string();
    }
    return res;
}

LoadGameResult loadGameFromFile(
    GameEngine& engine,
    const WorldDefinition& world,
    const std::filesystem::path& filePath,
    std::optional<std::uint32_t> seed)
{
    LoadGameResult res;
    std::ifstream in(filePath, std::ios::binary);
    if (!in.is_open()) {
        res.error = "Unable to open save file: " + filePath.string();
        return res;
    }
    std::ostringstream ss;
    ss << in.rdbuf();

    res = deserializeGame(ss.str());
    if (!res.ok) {
        return res;
    }
    if (!engine.restoreSnapshot(world, res.snapshot, seed)) {
        res.ok = false;
        res.error = "Snapshot is incompatible with the loaded world definition";
    }
    return res;
}

} // namespace ksirk::core
