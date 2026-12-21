#include "ksirk_core/ai_controller.hpp"
#include "ksirk_core/c_api.h"
#include "ksirk_core/dice.hpp"
#include "ksirk_core/game_engine.hpp"
#include "ksirk_core/map_mask.hpp"
#include "ksirk_core/serialization.hpp"
#include "ksirk_core/world_definition.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

using namespace ksirk::core;

namespace {

int g_failures = 0;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "FAIL [" << __FILE__ << ":" << __LINE__ << "]: " << #cond << "\n";        \
            ++g_failures;                                                                          \
        }                                                                                          \
    } while (false)

WorldDefinition makeTinyWorld()
{
    WorldDefinition w;
    w.name = "TinyTestWorld";
    w.width = 400;
    w.height = 300;

    // 4 countries in 2 continents:
    // Continent A (bonus 2): C0 -- C1
    // Continent B (bonus 3): C2 -- C3
    // Cross link: C1 -- C2
    w.countries.resize(4);
    for (int i = 0; i < 4; ++i) {
        w.countries[i].id = i;
        w.countries[i].name = "C" + std::to_string(i);
    }
    w.countries[0].neighbourIndices = {1};
    w.countries[1].neighbourIndices = {0, 2};
    w.countries[2].neighbourIndices = {1, 3};
    w.countries[3].neighbourIndices = {2};

    ContinentDef ca;
    ca.id = 0;
    ca.name = "Alpha";
    ca.bonus = 2;
    ca.countryIndices = {0, 1};
    w.continents.push_back(ca);

    ContinentDef cb;
    cb.id = 1;
    cb.name = "Beta";
    cb.bonus = 3;
    cb.countryIndices = {2, 3};
    w.continents.push_back(cb);

    return w;
}

void testDiceCombatRules()
{
    // 3v2 attacker wins both and conquers 2-army defender
    auto r1 = Dice::resolveDice({1, 6, 5}, {4, 5}, 2);
    CHECK(r1.attackerDice[0] == 6 && r1.attackerDice[1] == 5 && r1.attackerDice[2] == 1);
    CHECK(r1.defenderDice[0] == 5 && r1.defenderDice[1] == 4);
    CHECK(r1.attackerLosses == 0);
    CHECK(r1.defenderLosses == 2);
    CHECK(r1.defenderConquered == true);

    // Ties go to defender
    auto r2 = Dice::resolveDice({5, 4, 3}, {5, 4}, 5);
    CHECK(r2.attackerLosses == 2);
    CHECK(r2.defenderLosses == 0);
    CHECK(r2.defenderConquered == false);

    // Split outcome
    auto r3 = Dice::resolveDice({6, 3, 2}, {5, 4}, 2);
    CHECK(r3.attackerLosses == 1);
    CHECK(r3.defenderLosses == 1);
    CHECK(r3.defenderConquered == false);

    // 1v2 combat only compares highest die
    auto r4 = Dice::resolveDice({6, -1, -1}, {5, 5}, 1);
    CHECK(r4.attackerLosses == 0);
    CHECK(r4.defenderLosses == 1);
    CHECK(r4.defenderConquered == true);

    // Seeded determinism
    Dice d1(42);
    Dice d2(42);
    for (int i = 0; i < 20; ++i) {
        CHECK(d1.roll() == d2.roll());
    }
}

void testLoadDefaultWorldDesktop()
{
    auto res = loadWorldDefinition(KSIRK_DEFAULT_WORLD_DESKTOP);
    CHECK(res.ok);
    if (!res.ok) {
        std::cerr << "Load error: " << res.error << "\n";
        return;
    }

    const auto& w = res.world;
    CHECK(w.name == "Earth-like");
    CHECK(w.width == 1024);
    CHECK(w.height == 768);
    CHECK(w.countries.size() == 41);
    CHECK(w.continents.size() == 6);
    CHECK(w.nationalities.size() == 6);
    CHECK(w.goals.size() == 9);
    CHECK(w.poolSvgRelativePath == "Images/pool.svg");
    CHECK(w.mapMaskRelativePath == "Images/map-mask.png");

    auto alaskaIdx = w.findCountryIndex("Alaska");
    auto albertaIdx = w.findCountryIndex("Alberta");
    auto siberiaIdx = w.findCountryIndex("Siberia");
    CHECK(alaskaIdx.has_value());
    CHECK(albertaIdx.has_value());
    CHECK(siberiaIdx.has_value());
    if (alaskaIdx && albertaIdx && siberiaIdx) {
        const auto& nbs = w.countries[*alaskaIdx].neighbourIndices;
        CHECK(nbs.size() == 3);
        bool hasAlberta = false;
        bool hasSiberia = false;
        for (int idx : nbs) {
            if (idx == *albertaIdx) hasAlberta = true;
            if (idx == *siberiaIdx) hasSiberia = true;
        }
        CHECK(hasAlberta);
        CHECK(hasSiberia);
    }

    auto africaIdx = w.findContinentIndex("Africa");
    auto asiaIdx = w.findContinentIndex("Asia");
    CHECK(africaIdx.has_value());
    CHECK(asiaIdx.has_value());
    if (africaIdx) CHECK(w.continents[*africaIdx].bonus == 6);
    if (asiaIdx) CHECK(w.continents[*asiaIdx].bonus == 7);

    CHECK(w.sprites.count("flag") == 1);
    CHECK(w.sprites.count("infantry") == 1);
    CHECK(w.sprites.count("firing") == 1);
}

void testEngineFlowAndRules()
{
    auto world = makeTinyWorld();
    GameEngine engine;
    std::vector<PlayerConfig> players = {
        {"Alice", "France", false},
        {"Bob", "United Kingdom", true},
    };

    CHECK(engine.startNewGame(world, players, /*useGoals=*/false, /*seed=*/12345));
    CHECK(engine.phase() == GamePhase::InitialDistribution);
    CHECK(engine.currentPlayerId() == 0);
    CHECK(engine.countOwnedCountries(0) == 2);
    CHECK(engine.countOwnedCountries(1) == 2);

    // Place all initial armies for both players
    for (int p = 0; p < 2; ++p) {
        CHECK(engine.currentPlayerId() == p);
        int ownedCountry = -1;
        for (const auto& c : engine.countries()) {
            if (c.ownerPlayerId == p) {
                ownedCountry = c.countryIndex;
                break;
            }
        }
        CHECK(ownedCountry >= 0);
        auto avail = engine.players()[p].availableArmies;
        CHECK(avail >= 3);
        CHECK(engine.placeArmies(p, ownedCountry, avail));
    }

    CHECK(engine.phase() == GamePhase::SelectAttack);
    CHECK(engine.currentPlayerId() == 0);

    // End turn advances to player 1 in DistributeArmies phase
    CHECK(engine.endTurn());
    CHECK(engine.phase() == GamePhase::DistributeArmies);
    CHECK(engine.currentPlayerId() == 1);
    CHECK(engine.players()[1].availableArmies >= 3);
}

void testCApiOnRealWorld()
{
    KsirkEngineHandle* h = ksirk_engine_create();
    CHECK(h != nullptr);

    const char* names[] = {"Napoleon", "Wellington"};
    CHECK(ksirk_engine_start_from_world_file(h, KSIRK_DEFAULT_WORLD_DESKTOP, names, 2, 1, 777) == 1);
    CHECK(ksirk_engine_get_country_count(h) == 41);
    CHECK(ksirk_engine_get_phase(h) == KSIRK_PHASE_INITIAL_DISTRIBUTION);
    CHECK(ksirk_engine_get_current_player(h) == 0);

    // Distribute all initial armies for both players via C API
    // On 41-country Earth-like with 2 players: floor(41 * 2.5 / 2) = 51 total -> 30 or 31 to place
    for (int p = 0; p < 2; ++p) {
        int32_t avail = ksirk_engine_get_player_available_armies(h, p);
        CHECK(avail == 30 || avail == 31);
        int32_t targetCountry = -1;
        for (int32_t i = 0; i < 41; ++i) {
            KsirkCountryInfo info{};
            CHECK(ksirk_engine_get_country_info(h, i, &info) == 1);
            if (info.owner_player_id == p) {
                targetCountry = i;
                break;
            }
        }
        CHECK(targetCountry >= 0);
        CHECK(ksirk_engine_place_armies(h, p, targetCountry, static_cast<uint32_t>(avail)) == 1);
    }

    CHECK(ksirk_engine_get_phase(h) == KSIRK_PHASE_SELECT_ATTACK);
    CHECK(ksirk_engine_get_country_name(h, 0) != nullptr);

    // End turn and verify transition to player 1 reinforcement phase
    CHECK(ksirk_engine_end_turn(h) == 1);
    CHECK(ksirk_engine_get_phase(h) == KSIRK_PHASE_DISTRIBUTE_ARMIES);
    CHECK(ksirk_engine_get_current_player(h) == 1);

    // Load real map-mask.png via C API and verify hit-testing
    CHECK(ksirk_engine_load_map_mask_file(h, KSIRK_DEFAULT_MAP_MASK) == 1);
    CHECK(ksirk_engine_country_at(h, 48.0, 220.5, 1.0) == 5);   // Alaska
    CHECK(ksirk_engine_country_at(h, 244.0, 355.0, 1.0) == 1);  // Eastern US
    CHECK(ksirk_engine_country_at(h, 0.0, 0.0, 1.0) == -1);     // Ocean

    // Step AI via C API for player 1
    KsirkAiStepResultC step{};
    CHECK(ksirk_engine_ai_step(h, &step) == 1);
    CHECK(step.action == KSIRK_AI_PLACED_ARMIES);
    CHECK(step.player_id == 1);
    CHECK(ksirk_engine_ai_play_turn(h) >= 1);

    ksirk_engine_destroy(h);
}

void testMapMaskHitTesting()
{
    auto worldRes = loadWorldDefinition(KSIRK_DEFAULT_WORLD_DESKTOP);
    CHECK(worldRes.ok);
    if (!worldRes.ok) {
        return;
    }

    // 1. Cross-platform pixel buffer loader (2x2 BGRA32)
    {
        std::uint8_t bgra[2 * 2 * 4] = {
            3, 0, 0, 255,    // (0,0) -> blue=3
            255, 255, 255, 255, // (1,0) -> ocean
            0, 10, 20, 255,  // (0,1) -> blue=0
            40, 0, 0, 255,   // (1,1) -> blue=40
        };
        MapMask synthetic;
        auto r = synthetic.loadFromPixels(2, 2, bgra, 2 * 4, PixelFormat::BGRA32, 41);
        CHECK(r.ok);
        CHECK(synthetic.countryAt(0, 0) == 3);
        CHECK(!synthetic.countryAt(1, 0).has_value());
        CHECK(synthetic.countryAt(0, 1) == 0);
        CHECK(synthetic.countryAt(1, 1) == 40);
        CHECK(!synthetic.countryAt(-1, 0).has_value());
        CHECK(!synthetic.countryAt(2, 0).has_value());
    }

    // 2. Native Windows WIC loader on real KsirK map-mask.png
    MapMask mask;
    auto loadRes = mask.loadFromFile(KSIRK_DEFAULT_MAP_MASK, static_cast<int>(worldRes.world.countries.size()));
    CHECK(loadRes.ok);
    if (!loadRes.ok) {
        std::cerr << "MapMask load error: " << loadRes.error << "\n";
        return;
    }

    CHECK(mask.width() == 1024);
    CHECK(mask.height() == 768);

    auto alaska = worldRes.world.findCountryIndex("Alaska");
    auto easternUs = worldRes.world.findCountryIndex("Eastern US");
    auto china = worldRes.world.findCountryIndex("China");
    CHECK(alaska.has_value() && easternUs.has_value() && china.has_value());

    if (alaska) {
        const auto pt = worldRes.world.countries[static_cast<std::size_t>(*alaska)].centralPoint;
        CHECK(mask.countryAt(pt.x, pt.y, 1.0) == *alaska);
        CHECK(mask.countryAt(pt.x * 1.5, pt.y * 1.5, 1.5) == *alaska);
    }
    if (easternUs) {
        const auto pt = worldRes.world.countries[static_cast<std::size_t>(*easternUs)].centralPoint;
        CHECK(mask.countryAt(pt.x, pt.y, 1.0) == *easternUs);
    }
    if (china) {
        const auto pt = worldRes.world.countries[static_cast<std::size_t>(*china)].centralPoint;
        CHECK(mask.countryAt(pt.x, pt.y, 1.0) == *china);
    }
    CHECK(!mask.countryAt(0.0, 0.0, 1.0).has_value());
}

void testAiVsAiFullGameSimulation()
{
    auto worldRes = loadWorldDefinition(KSIRK_DEFAULT_WORLD_DESKTOP);
    CHECK(worldRes.ok);
    if (!worldRes.ok) {
        return;
    }

    GameEngine engine;
    std::vector<PlayerConfig> players = {
        {"AI-France", "France", true},
        {"AI-UK", "United Kingdom", true},
        {"AI-US", "United States", true},
        {"AI-Japan", "Japan", true},
    };

    CHECK(engine.startNewGame(worldRes.world, players, /*useGoals=*/true, /*seed=*/2026));

    AiController ai;
    int turnsPlayed = 0;
    int totalSteps = 0;
    constexpr int maxTurns = 500;

    while (engine.phase() != GamePhase::GameOver && turnsPlayed < maxTurns) {
        const int steps = ai.playTurn(engine);
        CHECK(steps > 0);
        totalSteps += steps;
        ++turnsPlayed;
    }

    std::cout << "AI-vs-AI simulation finished in " << turnsPlayed
              << " player-turns (" << totalSteps << " steps), winner="
              << engine.winnerPlayerId() << "\n";

    CHECK(engine.phase() == GamePhase::GameOver);
    CHECK(engine.winnerPlayerId() >= 0 && engine.winnerPlayerId() < 4);
    if (engine.winnerPlayerId() >= 0) {
        CHECK(engine.checkGoalReached(engine.winnerPlayerId()));
    }
}

void testSaveLoadRoundTrip()
{
    auto worldRes = loadWorldDefinition(KSIRK_DEFAULT_WORLD_DESKTOP);
    CHECK(worldRes.ok);
    if (!worldRes.ok) {
        return;
    }

    GameEngine engine;
    std::vector<PlayerConfig> players = {
        {"Human", "France", false},
        {"AI-One", "United Kingdom", true},
        {"AI-Two", "United States", true},
    };
    CHECK(engine.startNewGame(worldRes.world, players, /*useGoals=*/true, /*seed=*/999));

    // Play 8 player-turns so armies, owners, and turn numbers diverge from initial state
    AiController ai;
    for (int t = 0; t < 8 && engine.phase() != GamePhase::GameOver; ++t) {
        CHECK(ai.playTurn(engine) > 0);
    }

    // 1. In-memory serialize / deserialize round-trip
    auto saved = serializeGame(engine);
    CHECK(saved.ok);
    auto loaded = deserializeGame(saved.data);
    CHECK(loaded.ok);
    CHECK(loaded.worldName == "Earth-like");

    GameEngine restored;
    CHECK(restored.restoreSnapshot(worldRes.world, loaded.snapshot, /*seed=*/1234));
    CHECK(restored.phase() == engine.phase());
    CHECK(restored.currentPlayerId() == engine.currentPlayerId());
    CHECK(restored.turnNumber() == engine.turnNumber());
    CHECK(restored.players().size() == engine.players().size());
    CHECK(restored.countries().size() == engine.countries().size());

    for (std::size_t i = 0; i < engine.players().size(); ++i) {
        CHECK(restored.players()[i].name == engine.players()[i].name);
        CHECK(restored.players()[i].isAI == engine.players()[i].isAI);
        CHECK(restored.players()[i].alive == engine.players()[i].alive);
        CHECK(restored.players()[i].availableArmies == engine.players()[i].availableArmies);
        CHECK(restored.players()[i].goal.definition.type == engine.players()[i].goal.definition.type);
    }
    for (std::size_t i = 0; i < engine.countries().size(); ++i) {
        CHECK(restored.countries()[i].ownerPlayerId == engine.countries()[i].ownerPlayerId);
        CHECK(restored.countries()[i].armies == engine.countries()[i].armies);
    }

    // Resume restored game to completion to confirm restored state is 100% playable
    int resumedTurns = 0;
    while (restored.phase() != GamePhase::GameOver && resumedTurns < 500) {
        CHECK(ai.playTurn(restored) > 0);
        ++resumedTurns;
    }
    CHECK(restored.phase() == GamePhase::GameOver);

    // 2. C ABI file save/load + introspection queries
    const auto tempSavePath = std::filesystem::temp_directory_path() / "ksirk_core_test_save.ksirk";
    KsirkEngineHandle* h1 = ksirk_engine_create();
    const char* names[] = {"PlayerOne", "BotTwo"};
    const int32_t isAi[] = {0, 1};
    CHECK(ksirk_engine_start_game_ex(h1, KSIRK_DEFAULT_WORLD_DESKTOP, names, isAi, 2, 1, 555) == 1);

    KsirkWorldInfoC wInfo{};
    CHECK(ksirk_engine_get_world_info(h1, &wInfo) == 1);
    CHECK(wInfo.width == 1024 && wInfo.height == 768 && wInfo.country_count == 41 && wInfo.continent_count == 6);
    CHECK(ksirk_engine_get_player_count(h1) == 2);

    KsirkPlayerInfoC p0{}, p1{};
    CHECK(ksirk_engine_get_player_info(h1, 0, &p0) == 1);
    CHECK(ksirk_engine_get_player_info(h1, 1, &p1) == 1);
    CHECK(p0.is_ai == 0 && p1.is_ai == 1 && p0.alive == 1 && p1.alive == 1);

    // Run 3 AI turns and save to file
    for (int i = 0; i < 3; ++i) {
        CHECK(ksirk_engine_ai_play_turn(h1) > 0);
    }
    const std::string savePathStr = tempSavePath.string();
    CHECK(ksirk_engine_save_file(h1, savePathStr.c_str()) == 1);

    // Load into a brand-new C ABI handle
    KsirkEngineHandle* h2 = ksirk_engine_create();
    CHECK(ksirk_engine_load_file(h2, KSIRK_DEFAULT_WORLD_DESKTOP, savePathStr.c_str(), 555) == 1);
    CHECK(ksirk_engine_get_phase(h2) == ksirk_engine_get_phase(h1));
    CHECK(ksirk_engine_get_current_player(h2) == ksirk_engine_get_current_player(h1));
    CHECK(ksirk_engine_get_turn_number(h2) == ksirk_engine_get_turn_number(h1));

    for (int32_t c = 0; c < 41; ++c) {
        KsirkCountryInfo c1{}, c2{};
        CHECK(ksirk_engine_get_country_info(h1, c, &c1) == 1);
        CHECK(ksirk_engine_get_country_info(h2, c, &c2) == 1);
        CHECK(c1.owner_player_id == c2.owner_player_id && c1.armies == c2.armies);
    }

    ksirk_engine_destroy(h1);
    ksirk_engine_destroy(h2);
    std::error_code ec;
    std::filesystem::remove(tempSavePath, ec);
}

void testClaimCountriesDraftMode()
{
    auto worldRes = loadWorldDefinition(KSIRK_DEFAULT_WORLD_DESKTOP);
    CHECK(worldRes.ok);
    if (!worldRes.ok) return;

    GameEngine engine;
    std::vector<PlayerConfig> players = {
        {"Alice", "France", false},
        {"Bot1", "United Kingdom", true},
        {"Bot2", "United States", true},
        {"Bot3", "Belgium", true},
    };
    CHECK(engine.startNewGame(worldRes.world, players, true, 2027, /*claimCountriesManually=*/true));
    CHECK(engine.phase() == GamePhase::ClaimCountries);
    CHECK(engine.countUnclaimedCountries() == 41);
    // 4 players on 41 countries: floor(41 * 2.5 / 4) = 25 total armies each
    CHECK(engine.players()[0].availableArmies == 25);

    AiController ai;
    int claimSteps = 0;
    while (engine.phase() == GamePhase::ClaimCountries && claimSteps < 100) {
        auto step = ai.step(engine);
        CHECK(step.action == AiActionType::ClaimedCountry);
        ++claimSteps;
    }
    CHECK(claimSteps == 41);
    CHECK(engine.countUnclaimedCountries() == 0);
    CHECK(engine.phase() == GamePhase::InitialDistribution);
    // After claiming 11 (or 10) countries, player 0 has 25 - 11 = 14 armies left to place!
    CHECK(engine.players()[0].availableArmies == 14);

    // Verify manual placement + right-click undo + explicit finishPlacement
    int p0Country = -1;
    for (const auto& c : engine.countries()) {
        if (c.ownerPlayerId == 0) { p0Country = c.countryIndex; break; }
    }
    CHECK(p0Country >= 0);
    const std::uint32_t startArmies = engine.countries()[static_cast<std::size_t>(p0Country)].armies;
    // Cannot remove before placing anything
    CHECK(!engine.removePlacedArmies(0, p0Country, 1));
    // Place all 14 without autoAdvance -> stays in InitialDistribution with 0 left!
    CHECK(engine.placeArmies(0, p0Country, 14, /*autoAdvance=*/false));
    CHECK(engine.phase() == GamePhase::InitialDistribution);
    CHECK(engine.currentPlayerId() == 0);
    CHECK(engine.players()[0].availableArmies == 0);
    CHECK(engine.placedThisRound(p0Country) == 14);
    // Remove 3 back to pool
    CHECK(engine.removePlacedArmies(0, p0Country, 3));
    CHECK(engine.players()[0].availableArmies == 3);
    CHECK(engine.countries()[static_cast<std::size_t>(p0Country)].armies == startArmies + 11);
    // Cannot finishPlacement while armies remain
    CHECK(!engine.finishPlacement(0));
    // Re-place final 3 and finishPlacement explicitly -> advances to player 1!
    CHECK(engine.placeArmies(0, p0Country, 3, /*autoAdvance=*/false));
    CHECK(engine.finishPlacement(0));
    CHECK(engine.currentPlayerId() == 1);
}

} // namespace

int main()
{
    testDiceCombatRules();
    testLoadDefaultWorldDesktop();
    testEngineFlowAndRules();
    testMapMaskHitTesting();
    testCApiOnRealWorld();
    testAiVsAiFullGameSimulation();
    testSaveLoadRoundTrip();
    testClaimCountriesDraftMode();

    if (g_failures == 0) {
        std::cout << "ALL ksirk_core TESTS PASSED!\n";
        return EXIT_SUCCESS;
    }
    std::cerr << g_failures << " test assertion(s) FAILED.\n";
    return EXIT_FAILURE;
}
