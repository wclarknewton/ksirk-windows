#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdint>
#include <string>

namespace ksirk::win32 {

// Displays a DPI-scaled modal Win32 dialog to choose how many armies to move
// into a newly conquered territory (with Keep Min, Split 50/50, Move All buttons + slider).
std::uint32_t showInvasionDialog(
    HWND owner,
    HINSTANCE hInstance,
    HFONT uiFont,
    HFONT boldFont,
    const std::string& fromCountryName,
    const std::string& toCountryName,
    std::uint32_t totalFromArmies,
    std::uint32_t minMove,
    std::uint32_t maxMove);

} // namespace ksirk::win32
