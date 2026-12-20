#ifndef KSIRK_CORE_C_API_H
#define KSIRK_CORE_C_API_H

#include <stdint.h>

#ifdef _WIN32
#  ifdef KSIRK_CORE_BUILD_SHARED
#    define KSIRK_CORE_API __declspec(dllexport)
#  elif defined(KSIRK_CORE_USE_SHARED)
#    define KSIRK_CORE_API __declspec(dllimport)
#  else
#    define KSIRK_CORE_API
#  endif
#else
#  define KSIRK_CORE_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct KsirkEngineHandle KsirkEngineHandle;

typedef enum KsirkPhase {
    KSIRK_PHASE_SETUP = 0,
    KSIRK_PHASE_INITIAL_DISTRIBUTION = 1,
    KSIRK_PHASE_DISTRIBUTE_ARMIES = 2,
    KSIRK_PHASE_SELECT_ATTACK = 3,
    KSIRK_PHASE_INVADE = 4,
    KSIRK_PHASE_GAME_OVER = 5,
    KSIRK_PHASE_CLAIM_COUNTRIES = 6
} KsirkPhase;

typedef struct KsirkCountryInfo {
    int32_t country_index;
    int32_t owner_player_id;
    uint32_t armies;
    double flag_x;
    double flag_y;
    double central_x;
    double central_y;
} KsirkCountryInfo;

typedef struct KsirkWorldInfoC {
    int32_t width;
    int32_t height;
    int32_t country_count;
    int32_t continent_count;
    const char* name;
    const char* pool_svg_rel_path;
    const char* map_mask_rel_path;
} KsirkWorldInfoC;

typedef struct KsirkPlayerInfoC {
    int32_t id;
    int32_t is_ai;
    int32_t alive;
    uint32_t available_armies;
    uint32_t owned_countries;
    const char* name;
    const char* nationality;
    const char* goal_description;
} KsirkPlayerInfoC;

typedef struct KsirkInvasionInfoC {
    int32_t from_country_index;
    int32_t to_country_index;
    uint32_t min_armies;
    uint32_t max_armies;
} KsirkInvasionInfoC;

typedef struct KsirkAttackResultC {
    int32_t valid;
    int32_t attacker_dice[3];
    int32_t defender_dice[2];
    uint32_t attacker_losses;
    uint32_t defender_losses;
    int32_t defender_conquered;
    int32_t eliminated_player_id;
    int32_t game_over;
    int32_t winner_player_id;
} KsirkAttackResultC;

typedef enum KsirkPixelFormatC {
    KSIRK_PIXEL_RGB24 = 0,
    KSIRK_PIXEL_RGBA32 = 1,
    KSIRK_PIXEL_BGRA32 = 2,
    KSIRK_PIXEL_GRAY8 = 3
} KsirkPixelFormatC;

typedef enum KsirkAiActionC {
    KSIRK_AI_NONE = 0,
    KSIRK_AI_PLACED_ARMIES = 1,
    KSIRK_AI_ATTACKED = 2,
    KSIRK_AI_INVADED = 3,
    KSIRK_AI_SHIFTED = 4,
    KSIRK_AI_ENDED_TURN = 5,
    KSIRK_AI_CLAIMED_COUNTRY = 6
} KsirkAiActionC;

typedef struct KsirkAiStepResultC {
    KsirkAiActionC action;
    int32_t player_id;
    int32_t from_country_index;
    int32_t to_country_index;
    uint32_t army_count;
    KsirkAttackResultC attack_result;
} KsirkAiStepResultC;

KSIRK_CORE_API KsirkEngineHandle* ksirk_engine_create(void);
KSIRK_CORE_API void ksirk_engine_destroy(KsirkEngineHandle* handle);

KSIRK_CORE_API int32_t ksirk_engine_start_from_world_file(
    KsirkEngineHandle* handle,
    const char* world_desktop_utf8,
    const char* const* player_names,
    int32_t player_count,
    int32_t use_goals,
    uint32_t seed);

KSIRK_CORE_API int32_t ksirk_engine_start_game_ex(
    KsirkEngineHandle* handle,
    const char* world_desktop_utf8,
    const char* const* player_names,
    const int32_t* player_is_ai,
    int32_t player_count,
    int32_t use_goals,
    uint32_t seed);

KSIRK_CORE_API KsirkPhase ksirk_engine_get_phase(const KsirkEngineHandle* handle);
KSIRK_CORE_API int32_t ksirk_engine_get_current_player(const KsirkEngineHandle* handle);
KSIRK_CORE_API int32_t ksirk_engine_get_winner(const KsirkEngineHandle* handle);
KSIRK_CORE_API int32_t ksirk_engine_get_turn_number(const KsirkEngineHandle* handle);
KSIRK_CORE_API int32_t ksirk_engine_get_country_count(const KsirkEngineHandle* handle);
KSIRK_CORE_API int32_t ksirk_engine_get_player_count(const KsirkEngineHandle* handle);
KSIRK_CORE_API int32_t ksirk_engine_get_player_available_armies(const KsirkEngineHandle* handle, int32_t player_id);

KSIRK_CORE_API int32_t ksirk_engine_get_world_info(
    const KsirkEngineHandle* handle,
    KsirkWorldInfoC* out_info);

KSIRK_CORE_API int32_t ksirk_engine_get_player_info(
    const KsirkEngineHandle* handle,
    int32_t player_id,
    KsirkPlayerInfoC* out_info);

KSIRK_CORE_API int32_t ksirk_engine_get_invasion_info(
    const KsirkEngineHandle* handle,
    KsirkInvasionInfoC* out_info);

KSIRK_CORE_API int32_t ksirk_engine_can_attack(
    const KsirkEngineHandle* handle,
    int32_t from_country_index,
    int32_t to_country_index);

KSIRK_CORE_API int32_t ksirk_engine_can_shift(
    const KsirkEngineHandle* handle,
    int32_t from_country_index,
    int32_t to_country_index);

KSIRK_CORE_API int32_t ksirk_engine_get_country_info(
    const KsirkEngineHandle* handle,
    int32_t country_index,
    KsirkCountryInfo* out_info);

KSIRK_CORE_API const char* ksirk_engine_get_country_name(
    const KsirkEngineHandle* handle,
    int32_t country_index);

KSIRK_CORE_API int32_t ksirk_engine_claim_country(
    KsirkEngineHandle* handle,
    int32_t player_id,
    int32_t country_index);

KSIRK_CORE_API int32_t ksirk_engine_place_armies(
    KsirkEngineHandle* handle,
    int32_t player_id,
    int32_t country_index,
    uint32_t count);

KSIRK_CORE_API int32_t ksirk_engine_attack(
    KsirkEngineHandle* handle,
    int32_t from_country_index,
    int32_t to_country_index,
    uint32_t attack_dice,
    uint32_t defend_dice,
    KsirkAttackResultC* out_result);

KSIRK_CORE_API int32_t ksirk_engine_invade(
    KsirkEngineHandle* handle,
    uint32_t armies_to_move);

KSIRK_CORE_API int32_t ksirk_engine_shift(
    KsirkEngineHandle* handle,
    int32_t from_country_index,
    int32_t to_country_index,
    uint32_t count);

KSIRK_CORE_API int32_t ksirk_engine_end_turn(KsirkEngineHandle* handle);

// Map mask hit-testing (returns 0-based country index, or -1 for ocean / out of bounds)
KSIRK_CORE_API int32_t ksirk_engine_load_map_mask_file(
    KsirkEngineHandle* handle,
    const char* mask_image_utf8);

KSIRK_CORE_API int32_t ksirk_engine_load_map_mask_pixels(
    KsirkEngineHandle* handle,
    int32_t width,
    int32_t height,
    const uint8_t* pixels,
    uint32_t stride_bytes,
    KsirkPixelFormatC format);

KSIRK_CORE_API int32_t ksirk_engine_country_at(
    const KsirkEngineHandle* handle,
    double x,
    double y,
    double zoom);

// AI execution
KSIRK_CORE_API int32_t ksirk_engine_ai_step(
    KsirkEngineHandle* handle,
    KsirkAiStepResultC* out_step);

KSIRK_CORE_API int32_t ksirk_engine_ai_play_turn(KsirkEngineHandle* handle);

// Save / Load game state (ksirk-save-v1)
KSIRK_CORE_API int32_t ksirk_engine_save_file(
    const KsirkEngineHandle* handle,
    const char* save_path_utf8);

KSIRK_CORE_API int32_t ksirk_engine_load_file(
    KsirkEngineHandle* handle,
    const char* world_desktop_utf8,
    const char* save_path_utf8,
    uint32_t seed);

#ifdef __cplusplus
}
#endif

#endif // KSIRK_CORE_C_API_H
