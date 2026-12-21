#pragma once

#include "ksirk_core/game_engine.hpp"
#include "ksirk_core/world_definition.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <vector>

namespace ksirk::win32 {

struct NewGameOptions {
    std::vector<ksirk::core::PlayerConfig> players;
    bool useGoals = false;
    bool claimCountriesManually = false;
};

// Displays a native modal Win32 New Game configuration dialog.
// Returns true if the user clicked "Start Game", false on Cancel.
bool showNewGameDialog(
    HWND owner,
    HINSTANCE hInstance,
    HFONT uiFont,
    const ksirk::core::WorldDefinition& world,
    NewGameOptions& outOptions);

} // namespace ksirk::win32
