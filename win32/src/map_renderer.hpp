#pragma once

#include "ksirk_core/game_engine.hpp"
#include "ksirk_core/map_mask.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace ksirk::win32 {

struct PlayerColor {
    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
};

constexpr std::array<PlayerColor, 6> kPlayerPalette = {{
    {220,  58,  58}, // 0: Crimson Red
    { 46, 125, 225}, // 1: Royal Blue
    { 46, 175,  88}, // 2: Emerald Green
    {235, 168,  34}, // 3: Gold Amber
    {158,  72, 214}, // 4: Royal Purple
    { 24, 178, 186}, // 5: Teal Cyan
}};

inline PlayerColor getPlayerColor(int playerId)
{
    if (playerId < 0) {
        return {128, 128, 128};
    }
    return kPlayerPalette[static_cast<std::size_t>(playerId) % kPlayerPalette.size()];
}

struct RenderViewState {
    int hoveredCountry = -1;
    int selectedCountry = -1;
    int battleFromCountry = -1;
    int battleToCountry = -1;
    bool showShiftTargets = false;
    bool isDragging = false;
    int dragFromCountry = -1;
    float dragCursorX = 0.0f;
    float dragCursorY = 0.0f;
};

class MapRenderer {
public:
    MapRenderer();
    ~MapRenderer();

    MapRenderer(const MapRenderer&) = delete;
    MapRenderer& operator=(const MapRenderer&) = delete;

    bool initialize(HWND hwnd);
    void resize(UINT width, UINT height);
    void setDpiScale(float dpiScale);

    bool loadSkinBitmaps(
        const std::filesystem::path& mapImagePath,
        const std::filesystem::path& mapMaskPath,
        int countryCount);

    void markOverlayDirty() { m_overlayDirty = true; }

    // Convert window-client coordinates (px) to map-space coordinates (0..mapW, 0..mapH).
    std::optional<D2D1_POINT_2F> clientToMap(float clientX, float clientY) const;
    std::optional<int> hitTestClient(float clientX, float clientY) const;

    void render(const ksirk::core::GameEngine& engine, const RenderViewState& view);

    const ksirk::core::MapMask& mapMask() const { return m_mapMask; }

private:
    bool ensureDeviceResources();
    void discardDeviceResources();
    bool loadMapBitmapFromFile(const std::filesystem::path& imagePath);
    void rebuildOverlayBitmap(const ksirk::core::GameEngine& engine, const RenderViewState& view);
    void drawNationalityFlag(const std::string& nationality, D2D1_POINT_2F anchor, float scale);
    void createFonts();
    D2D1_RECT_F computeMapDestRect() const;

    HWND m_hwnd = nullptr;
    float m_dpiScale = 1.0f;
    ID2D1Factory* m_d2dFactory = nullptr;
    ID2D1StrokeStyle* m_dashedStroke = nullptr;
    IDWriteFactory* m_dwriteFactory = nullptr;
    IDWriteTextFormat* m_badgeFont = nullptr;
    IDWriteTextFormat* m_labelFont = nullptr;

    ID2D1HwndRenderTarget* m_renderTarget = nullptr;
    ID2D1Bitmap* m_mapBitmap = nullptr;
    ID2D1Bitmap* m_overlayBitmap = nullptr;
    ID2D1SolidColorBrush* m_brush = nullptr;

    std::filesystem::path m_mapImagePath;
    ksirk::core::MapMask m_mapMask;

    // Cached raw mask bytes (1 byte per pixel, 0..countryCount-1 or >=countryCount for ocean)
    int m_maskWidth = 0;
    int m_maskHeight = 0;
    std::vector<std::uint8_t> m_maskCache;
    std::vector<std::uint8_t> m_overlayRgba;
    bool m_overlayDirty = true;

    int m_lastHovered = -2;
    int m_lastSelected = -2;
    bool m_lastShowShift = false;
};

} // namespace ksirk::win32
