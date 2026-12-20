#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace ksirk::core {

enum class PixelFormat {
    RGB24,  // R, G, B (blue at byte +2)
    RGBA32, // R, G, B, A (blue at byte +2)
    BGRA32, // B, G, R, A (blue at byte +0) — native Windows WIC / Direct2D / WinUI format
    Gray8,  // 1 byte per pixel already containing the country index
};

struct MapMaskLoadResult {
    bool ok = false;
    std::string error;
};

// Decodes KsirK's map-mask.png (where each pixel's blue channel encodes the
// 0-based country index, and values >= countryCount represent ocean/background)
// into a compact 1-byte-per-pixel O(1) hit-test grid.
class MapMask {
public:
    MapMask() = default;

    bool isLoaded() const { return m_width > 0 && m_height > 0 && !m_indices.empty(); }
    int width() const { return m_width; }
    int height() const { return m_height; }
    int countryCount() const { return m_countryCount; }

    // Cross-platform loader from an already-decoded pixel buffer.
    MapMaskLoadResult loadFromPixels(
        int width,
        int height,
        const std::uint8_t* pixels,
        std::size_t strideBytes,
        PixelFormat format,
        int countryCount);

    // Native Windows loader (uses built-in WIC / windowscodecs.lib, zero third-party deps).
    MapMaskLoadResult loadFromFile(
        const std::filesystem::path& imagePath,
        int countryCount);

    // Matches KsirK's ONU::countryAt(point) semantics: divides (x, y) by zoom
    // and returns the 0-based country index, or std::nullopt if out of bounds / ocean.
    std::optional<int> countryAt(double x, double y, double zoom = 1.0) const;

    void clear();

private:
    int m_width = 0;
    int m_height = 0;
    int m_countryCount = 0;
    std::vector<std::uint8_t> m_indices;
};

} // namespace ksirk::core
