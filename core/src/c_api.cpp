#include "ksirk_core/c_api.h"

#include "ksirk_core/game_engine.hpp"
#include "ksirk_core/world_definition.hpp"

#include <filesystem>
#include <vector>

struct KsirkEngineHandle {
    ksirk::core::GameEngine engine;
};

extern "C" {

KsirkEngineHandle* ksirk_engine_create(void)
{
    return new KsirkEngineHandle();
}

void ksirk_engine_destroy(KsirkEngineHandle* handle)
{
    delete handle;
}

int32_t ksirk_engine_start_from_world_file(
    KsirkEngineHandle* handle,
    const char* world_desktop_utf8,
    const char* const* player_names,
    int32_t player_count,
    int32_t use_goals,
    uint32_t seed)
{
    if (!handle || !world_desktop_utf8 || !player_names || player_count < 2) {
        return 0;
    }

    auto loaded = ksirk::core::loadWorldDefinition(std::filesystem::path(world_desktop_utf8));
    if (!loaded.ok) {
        return 0;
    }

    std::vector<ksirk::core::PlayerConfig> players;
    players.reserve(static_cast<std::size_t>(player_count));
    for (int32_t i = 0; i < player_count; ++i) {
        ksirk::core::PlayerConfig cfg;
        cfg.name = player_names[i] ? player_names[i] : ("Player " + std::to_string(i + 1));
        if (!loaded.world.nationalities.empty()) {
            cfg.nationality = loaded.world.nationalities[static_cast<std::size_t>(i) % loaded.world.nationalities.size()].name;
        }
        players.push_back(std::move(cfg));
    }

    return handle->engine.startNewGame(std::move(loaded.world), players, use_goals != 0, seed) ? 1 : 0;
}

KsirkPhase ksirk_engine_get_phase(const KsirkEngineHandle* handle)
{
    if (!handle) {
        return KSIRK_PHASE_SETUP;
    }
    return static_cast<KsirkPhase>(handle->engine.phase());
}

int32_t ksirk_engine_get_current_player(const KsirkEngineHandle* handle)
{
    return handle ? handle->engine.currentPlayerId() : -1;
}

int32_t ksirk_engine_get_winner(const KsirkEngineHandle* handle)
{
    return handle ? handle->engine.winnerPlayerId() : -1;
}

int32_t ksirk_engine_get_country_count(const KsirkEngineHandle* handle)
{
    return handle ? static_cast<int32_t>(handle->engine.countries().size()) : 0;
}

int32_t ksirk_engine_get_player_available_armies(const KsirkEngineHandle* handle, int32_t player_id)
{
    if (!handle || player_id < 0 || static_cast<std::size_t>(player_id) >= handle->engine.players().size()) {
        return -1;
    }
    return static_cast<int32_t>(handle->engine.players()[static_cast<std::size_t>(player_id)].availableArmies);
}

int32_t ksirk_engine_get_country_info(
    const KsirkEngineHandle* handle,
    int32_t country_index,
    KsirkCountryInfo* out_info)
{
    if (!handle || !out_info || country_index < 0
        || static_cast<std::size_t>(country_index) >= handle->engine.countries().size()) {
        return 0;
    }
    const auto& st = handle->engine.countries()[static_cast<std::size_t>(country_index)];
    const auto& def = handle->engine.world().countries[static_cast<std::size_t>(country_index)];
    out_info->country_index = st.countryIndex;
    out_info->owner_player_id = st.ownerPlayerId;
    out_info->armies = st.armies;
    out_info->flag_x = def.flagPoint.x;
    out_info->flag_y = def.flagPoint.y;
    out_info->central_x = def.centralPoint.x;
    out_info->central_y = def.centralPoint.y;
    return 1;
}

const char* ksirk_engine_get_country_name(
    const KsirkEngineHandle* handle,
    int32_t country_index)
{
    if (!handle || country_index < 0
        || static_cast<std::size_t>(country_index) >= handle->engine.world().countries.size()) {
        return nullptr;
    }
    return handle->engine.world().countries[static_cast<std::size_t>(country_index)].name.c_str();
}

int32_t ksirk_engine_place_armies(
    KsirkEngineHandle* handle,
    int32_t player_id,
    int32_t country_index,
    uint32_t count)
{
    if (!handle) {
        return 0;
    }
    return handle->engine.placeArmies(player_id, country_index, count) ? 1 : 0;
}

int32_t ksirk_engine_attack(
    KsirkEngineHandle* handle,
    int32_t from_country_index,
    int32_t to_country_index,
    uint32_t attack_dice,
    uint32_t defend_dice,
    KsirkAttackResultC* out_result)
{
    if (!handle || !out_result) {
        return 0;
    }
    auto res = handle->engine.attack(from_country_index, to_country_index, attack_dice, defend_dice);
    out_result->valid = res.valid ? 1 : 0;
    for (int i = 0; i < 3; ++i) {
        out_result->attacker_dice[i] = res.combat.attackerDice[static_cast<std::size_t>(i)];
    }
    for (int i = 0; i < 2; ++i) {
        out_result->defender_dice[i] = res.combat.defenderDice[static_cast<std::size_t>(i)];
    }
    out_result->attacker_losses = res.combat.attackerLosses;
    out_result->defender_losses = res.combat.defenderLosses;
    out_result->defender_conquered = res.combat.defenderConquered ? 1 : 0;
    out_result->eliminated_player_id = res.eliminatedPlayerId;
    out_result->game_over = res.gameOver ? 1 : 0;
    out_result->winner_player_id = res.winnerPlayerId;
    return res.valid ? 1 : 0;
}

int32_t ksirk_engine_invade(KsirkEngineHandle* handle, uint32_t armies_to_move)
{
    return (handle && handle->engine.invade(armies_to_move)) ? 1 : 0;
}

int32_t ksirk_engine_shift(
    KsirkEngineHandle* handle,
    int32_t from_country_index,
    int32_t to_country_index,
    uint32_t count)
{
    return (handle && handle->engine.shift(from_country_index, to_country_index, count)) ? 1 : 0;
}

int32_t ksirk_engine_end_turn(KsirkEngineHandle* handle)
{
    return (handle && handle->engine.endTurn()) ? 1 : 0;
}

} // extern "C"
