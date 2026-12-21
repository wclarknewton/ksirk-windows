#pragma once

#include "ksirk_core/game_engine.hpp"
#include "ksirk_core/map_mask.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d2d1_3.h>
#include <d2d1svg.h>
#include <d3d11.h>
#include <dwrite.h>
#include <dxgi1_2.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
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

struct BattleBannerState {
    bool active = false;
    int attackerPlayerId = -1;
    int defenderPlayerId = -1;
    int fromCountryIndex = -1;
    int toCountryIndex = -1;
    std::array<int, 3> attackerDice{-1, -1, -1};
    std::array<int, 2> defenderDice{-1, -1};
    std::uint32_t attackerLosses = 0;
    std::uint32_t defenderLosses = 0;
    bool conquered = false;
    bool autoAttackRunning = false;
};

struct RenderViewState {
    int hoveredCountry = -1;
    int selectedCountry = -1;
    int battleFromCountry = -1;
    int battleToCountry = -1;
    bool showShiftTargets = false;
    bool showArmyNumbers = false;
    bool isDragging = false;
    int dragFromCountry = -1;
    float dragCursorX = 0.0f;
    float dragCursorY = 0.0f;
    BattleBannerState battleBanner;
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
        const std::filesystem::path& skinDir,
        const std::filesystem::path& mapImagePath,
        const std::filesystem::path& mapMaskPath,
        int countryCount);

    bool isUsingVectorSvg() const { return m_mapSvgDoc != nullptr; }

    void markOverlayDirty() { m_overlayDirty = true; }

    std::optional<D2D1_POINT_2F> clientToMap(float clientX, float clientY) const;
    std::optional<int> hitTestClient(float clientX, float clientY) const;

    void render(const ksirk::core::GameEngine& engine, const RenderViewState& view);

    const ksirk::core::MapMask& mapMask() const { return m_mapMask; }

private:
    bool ensureDeviceResources();
    void discardDeviceResources();
    bool createSwapChainTarget();
    ID2D1Bitmap1* loadBitmapFromFile(const std::filesystem::path& imagePath);
    bool loadMapSvgFromFile(const std::filesystem::path& svgPath);
    void ensureVectorMapCache(const D2D1_RECT_F& dst);
    void reloadSkinDeviceAssets();
    void rebuildOverlayBitmap(const ksirk::core::GameEngine& engine, const RenderViewState& view);

    void drawNationalityFlag(const std::string& nationality, D2D1_POINT_2F anchor, float scale);
    void drawVectorCannon(D2D1_POINT_2F center, PlayerColor accent, float scale);
    void drawVectorCavalry(D2D1_POINT_2F center, PlayerColor accent, float scale);
    void drawVectorInfantry(D2D1_POINT_2F center, PlayerColor accent, float scale);
    void drawDie(D2D1_RECT_F rc, int value, bool isAttacker, int outcomeSign);
    void drawBattleBanner(const ksirk::core::GameEngine& engine, const BattleBannerState& banner);
    void createFonts();
    D2D1_RECT_F computeMapDestRect() const;

    HWND m_hwnd = nullptr;
    float m_dpiScale = 1.0f;
    UINT m_clientWidth = 800;
    UINT m_clientHeight = 600;

    ID2D1Factory6* m_d2dFactory = nullptr;
    ID2D1StrokeStyle* m_dashedStroke = nullptr;
    IDWriteFactory* m_dwriteFactory = nullptr;
    IDWriteTextFormat* m_badgeFont = nullptr;
    IDWriteTextFormat* m_labelFont = nullptr;
    IDWriteTextFormat* m_bannerTitleFont = nullptr;
    IDWriteTextFormat* m_bannerSubFont = nullptr;

    // Modern Direct3D 11 + DXGI + Direct2D 1.3 (ID2D1DeviceContext5 for native GPU SVG)
    ID3D11Device* m_d3dDevice = nullptr;
    ID3D11DeviceContext* m_d3dContext = nullptr;
    IDXGISwapChain1* m_swapChain = nullptr;
    ID2D1Device5* m_d2dDevice = nullptr;
    ID2D1DeviceContext5* m_dc = nullptr;
    ID2D1Bitmap1* m_targetBitmap = nullptr;
    ID2D1SolidColorBrush* m_brush = nullptr;

    // Native vector SVG map + crisp resolution-matched GPU cache + raster fallback
    ID2D1SvgDocument* m_mapSvgDoc = nullptr;
    ID2D1Bitmap1* m_svgMapCache = nullptr;
    UINT m_svgCacheW = 0;
    UINT m_svgCacheH = 0;
    ID2D1Bitmap1* m_fallbackMapBitmap = nullptr;
    ID2D1Bitmap1* m_overlayBitmap = nullptr;

    std::filesystem::path m_skinDir;
    std::filesystem::path m_mapImagePath;
    ksirk::core::MapMask m_mapMask;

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
