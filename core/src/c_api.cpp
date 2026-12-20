#include "ksirk_core/c_api.h"

#include "ksirk_core/ai_controller.hpp"
#include "ksirk_core/game_engine.hpp"
#include "ksirk_core/map_mask.hpp"
#include "ksirk_core/serialization.hpp"
#include "ksirk_core/world_definition.hpp"

#include <filesystem>
#include <vector>

struct KsirkEngineHandle {
    ksirk::core::GameEngine engine;
    ksirk::core::MapMask mapMask;
    ksirk::core::AiController ai;
};

namespace {

void fillAttackResultC(const ksirk::core::AttackOutcome& res, KsirkAttackResultC& out)
{
    out.valid = res.valid ? 1 : 0;
    for (int i = 0; i < 3; ++i) {
        out.attacker_dice[i] = res.combat.attackerDice[static_cast<std::size_t>(i)];
    }
    for (int i = 0; i < 2; ++i) {
        out.defender_dice[i] = res.combat.defenderDice[static_cast<std::size_t>(i)];
    }
    out.attacker_losses = res.combat.attackerLosses;
    out.defender_losses = res.combat.defenderLosses;
    out.defender_conquered = res.combat.defenderConquered ? 1 : 0;
    out.eliminated_player_id = res.eliminatedPlayerId;
    out.game_over = res.gameOver ? 1 : 0;
    out.winner_player_id = res.winnerPlayerId;
}

} // namespace

extern "C" {

KsirkEngineHandle* ksirk_engine_create(void)
{
    return new KsirkEngineHandle();
}

void ksirk_engine_destroy(KsirkEngineHandle* handle)
{
    delete handle;
}

int32_t ksirk_engine_start_game_ex(
    KsirkEngineHandle* handle,
    const char* world_desktop_utf8,
    const char* const* player_names,
    const int32_t* player_is_ai,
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
        cfg.isAI = (player_is_ai != nullptr) ? (player_is_ai[i] != 0) : false;
        if (!loaded.world.nationalities.empty()) {
            cfg.nationality = loaded.world.nationalities[static_cast<std::size_t>(i) % loaded.world.nationalities.size()].name;
        }
        players.push_back(std::move(cfg));
    }

    return handle->engine.startNewGame(std::move(loaded.world), players, use_goals != 0, seed) ? 1 : 0;
}

int32_t ksirk_engine_start_from_world_file(
    KsirkEngineHandle* handle,
    const char* world_desktop_utf8,
    const char* const* player_names,
    int32_t player_count,
    int32_t use_goals,
    uint32_t seed)
{
    return ksirk_engine_start_game_ex(
        handle, world_desktop_utf8, player_names, nullptr, player_count, use_goals, seed);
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

int32_t ksirk_engine_get_turn_number(const KsirkEngineHandle* handle)
{
    return handle ? handle->engine.turnNumber() : 0;
}

int32_t ksirk_engine_get_country_count(const KsirkEngineHandle* handle)
{
    return handle ? static_cast<int32_t>(handle->engine.countries().size()) : 0;
}

int32_t ksirk_engine_get_player_count(const KsirkEngineHandle* handle)
{
    return handle ? static_cast<int32_t>(handle->engine.players().size()) : 0;
}

int32_t ksirk_engine_get_player_available_armies(const KsirkEngineHandle* handle, int32_t player_id)
{
    if (!handle || player_id < 0 || static_cast<std::size_t>(player_id) >= handle->engine.players().size()) {
        return -1;
    }
    return static_cast<int32_t>(handle->engine.players()[static_cast<std::size_t>(player_id)].availableArmies);
}

int32_t ksirk_engine_get_world_info(
    const KsirkEngineHandle* handle,
    KsirkWorldInfoC* out_info)
{
    if (!handle || !out_info || handle->engine.world().countries.empty()) {
        return 0;
    }
    const auto& w = handle->engine.world();
    out_info->width = w.width;
    out_info->height = w.height;
    out_info->country_count = static_cast<int32_t>(w.countries.size());
    out_info->continent_count = static_cast<int32_t>(w.continents.size());
    out_info->name = w.name.c_str();
    out_info->pool_svg_rel_path = w.poolSvgRelativePath.c_str();
    out_info->map_mask_rel_path = w.mapMaskRelativePath.c_str();
    return 1;
}

int32_t ksirk_engine_get_player_info(
    const KsirkEngineHandle* handle,
    int32_t player_id,
    KsirkPlayerInfoC* out_info)
{
    if (!handle || !out_info || player_id < 0
        || static_cast<std::size_t>(player_id) >= handle->engine.players().size()) {
        return 0;
    }
    const auto& p = handle->engine.players()[static_cast<std::size_t>(player_id)];
    out_info->id = p.id;
    out_info->is_ai = p.isAI ? 1 : 0;
    out_info->alive = p.alive ? 1 : 0;
    out_info->available_armies = p.availableArmies;
    out_info->owned_countries = handle->engine.countOwnedCountries(p.id);
    out_info->name = p.name.c_str();
    out_info->nationality = p.nationality.c_str();
    out_info->goal_description = p.goal.definition.description.c_str();
    return 1;
}

int32_t ksirk_engine_get_invasion_info(
    const KsirkEngineHandle* handle,
    KsirkInvasionInfoC* out_info)
{
    if (!handle || !out_info) {
        return 0;
    }
    out_info->from_country_index = handle->engine.pendingInvasionFrom();
    out_info->to_country_index = handle->engine.pendingInvasionTo();
    out_info->min_armies = handle->engine.minInvasionArmies();
    out_info->max_armies = handle->engine.maxInvasionArmies();
    return handle->engine.phase() == ksirk::core::GamePhase::Invade ? 1 : 0;
}

int32_t ksirk_engine_can_attack(
    const KsirkEngineHandle* handle,
    int32_t from_country_index,
    int32_t to_country_index)
{
    return (handle && handle->engine.canAttack(from_country_index, to_country_index)) ? 1 : 0;
}

int32_t ksirk_engine_can_shift(
    const KsirkEngineHandle* handle,
    int32_t from_country_index,
    int32_t to_country_index)
{
    return (handle && handle->engine.canShift(from_country_index, to_country_index)) ? 1 : 0;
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

int32_t ksirk_engine_claim_country(
    KsirkEngineHandle* handle,
    int32_t player_id,
    int32_t country_index)
{
    if (!handle) {
        return 0;
    }
    return handle->engine.claimCountry(player_id, country_index) ? 1 : 0;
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
    fillAttackResultC(res, *out_result);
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

int32_t ksirk_engine_load_map_mask_file(
    KsirkEngineHandle* handle,
    const char* mask_image_utf8)
{
    if (!handle || !mask_image_utf8) {
        return 0;
    }
    const int count = static_cast<int>(handle->engine.world().countries.size());
    if (count <= 0) {
        return 0;
    }
    auto res = handle->mapMask.loadFromFile(std::filesystem::path(mask_image_utf8), count);
    return res.ok ? 1 : 0;
}

int32_t ksirk_engine_load_map_mask_pixels(
    KsirkEngineHandle* handle,
    int32_t width,
    int32_t height,
    const uint8_t* pixels,
    uint32_t stride_bytes,
    KsirkPixelFormatC format)
{
    if (!handle) {
        return 0;
    }
    const int count = static_cast<int>(handle->engine.world().countries.size());
    if (count <= 0) {
        return 0;
    }
    auto res = handle->mapMask.loadFromPixels(
        width,
        height,
        pixels,
        stride_bytes,
        static_cast<ksirk::core::PixelFormat>(format),
        count);
    return res.ok ? 1 : 0;
}

int32_t ksirk_engine_country_at(
    const KsirkEngineHandle* handle,
    double x,
    double y,
    double zoom)
{
    if (!handle) {
        return -1;
    }
    auto idx = handle->mapMask.countryAt(x, y, zoom);
    return idx.has_value() ? static_cast<int32_t>(*idx) : -1;
}

int32_t ksirk_engine_ai_step(
    KsirkEngineHandle* handle,
    KsirkAiStepResultC* out_step)
{
    if (!handle) {
        return 0;
    }
    auto step = handle->ai.step(handle->engine);
    if (out_step) {
        out_step->action = static_cast<KsirkAiActionC>(step.action);
        out_step->player_id = step.playerId;
        out_step->from_country_index = step.fromCountryIndex;
        out_step->to_country_index = step.toCountryIndex;
        out_step->army_count = step.armyCount;
        fillAttackResultC(step.attackOutcome, out_step->attack_result);
    }
    return step.action != ksirk::core::AiActionType::None ? 1 : 0;
}

int32_t ksirk_engine_ai_play_turn(KsirkEngineHandle* handle)
{
    if (!handle) {
        return 0;
    }
    return handle->ai.playTurn(handle->engine);
}

int32_t ksirk_engine_save_file(
    const KsirkEngineHandle* handle,
    const char* save_path_utf8)
{
    if (!handle || !save_path_utf8) {
        return 0;
    }
    auto res = ksirk::core::saveGameToFile(handle->engine, std::filesystem::path(save_path_utf8));
    return res.ok ? 1 : 0;
}

int32_t ksirk_engine_load_file(
    KsirkEngineHandle* handle,
    const char* world_desktop_utf8,
    const char* save_path_utf8,
    uint32_t seed)
{
    if (!handle || !world_desktop_utf8 || !save_path_utf8) {
        return 0;
    }
    auto worldRes = ksirk::core::loadWorldDefinition(std::filesystem::path(world_desktop_utf8));
    if (!worldRes.ok) {
        return 0;
    }
    auto res = ksirk::core::loadGameFromFile(
        handle->engine,
        worldRes.world,
        std::filesystem::path(save_path_utf8),
        seed);
    return res.ok ? 1 : 0;
}

} // extern "C"
