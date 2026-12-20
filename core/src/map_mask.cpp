#include "ksirk_core/map_mask.hpp"

#include <cmath>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wincodec.h>
#endif

namespace ksirk::core {

void MapMask::clear()
{
    m_width = 0;
    m_height = 0;
    m_countryCount = 0;
    m_indices.clear();
}

MapMaskLoadResult MapMask::loadFromPixels(
    int width,
    int height,
    const std::uint8_t* pixels,
    std::size_t strideBytes,
    PixelFormat format,
    int countryCount)
{
    MapMaskLoadResult res;
    if (width <= 0 || height <= 0 || pixels == nullptr || countryCount <= 0) {
        res.error = "Invalid pixel buffer parameters";
        return res;
    }

    std::size_t bpp = 0;
    std::size_t blueOffset = 0;
    switch (format) {
    case PixelFormat::RGB24:
        bpp = 3;
        blueOffset = 2;
        break;
    case PixelFormat::RGBA32:
        bpp = 4;
        blueOffset = 2;
        break;
    case PixelFormat::BGRA32:
        bpp = 4;
        blueOffset = 0;
        break;
    case PixelFormat::Gray8:
        bpp = 1;
        blueOffset = 0;
        break;
    }

    if (strideBytes < static_cast<std::size_t>(width) * bpp) {
        res.error = "Stride is smaller than width * bytesPerPixel";
        return res;
    }

    m_width = width;
    m_height = height;
    m_countryCount = countryCount;
    m_indices.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));

    for (int y = 0; y < height; ++y) {
        const std::uint8_t* row = pixels + static_cast<std::size_t>(y) * strideBytes;
        std::uint8_t* dst = m_indices.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
        for (int x = 0; x < width; ++x) {
            dst[x] = row[static_cast<std::size_t>(x) * bpp + blueOffset];
        }
    }

    res.ok = true;
    return res;
}

MapMaskLoadResult MapMask::loadFromFile(
    const std::filesystem::path& imagePath,
    int countryCount)
{
    MapMaskLoadResult res;
#ifdef _WIN32
    if (countryCount <= 0) {
        res.error = "countryCount must be positive";
        return res;
    }

    const HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool didInitCom = SUCCEEDED(coHr);

    IWICImagingFactory* factory = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;

    auto cleanup = [&]() {
        if (converter) converter->Release();
        if (frame) frame->Release();
        if (decoder) decoder->Release();
        if (factory) factory->Release();
        if (didInitCom) CoUninitialize();
    };

    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory));
    if (FAILED(hr) || !factory) {
        res.error = "Failed to create WIC imaging factory";
        cleanup();
        return res;
    }

    const std::wstring widePath = imagePath.wstring();
    hr = factory->CreateDecoderFromFilename(
        widePath.c_str(),
        nullptr,
        GENERIC_READ,
        WICDecodeMetadataCacheOnLoad,
        &decoder);
    if (FAILED(hr) || !decoder) {
        res.error = "WIC failed to open mask image: " + imagePath.string();
        cleanup();
        return res;
    }

    hr = decoder->GetFrame(0, &frame);
    if (FAILED(hr) || !frame) {
        res.error = "WIC failed to read frame 0 from mask image";
        cleanup();
        return res;
    }

    UINT w = 0;
    UINT h = 0;
    hr = frame->GetSize(&w, &h);
    if (FAILED(hr) || w == 0 || h == 0) {
        res.error = "WIC failed to read mask image dimensions";
        cleanup();
        return res;
    }

    hr = factory->CreateFormatConverter(&converter);
    if (FAILED(hr) || !converter) {
        res.error = "WIC failed to create format converter";
        cleanup();
        return res;
    }

    hr = converter->Initialize(
        frame,
        GUID_WICPixelFormat32bppBGRA,
        WICBitmapDitherTypeNone,
        nullptr,
        0.0,
        WICBitmapPaletteTypeCustom);
    if (FAILED(hr)) {
        res.error = "WIC failed to convert mask image to BGRA32";
        cleanup();
        return res;
    }

    const UINT stride = w * 4;
    std::vector<std::uint8_t> buffer(static_cast<std::size_t>(stride) * static_cast<std::size_t>(h));
    hr = converter->CopyPixels(nullptr, stride, static_cast<UINT>(buffer.size()), buffer.data());
    if (FAILED(hr)) {
        res.error = "WIC failed to copy pixels from mask image";
        cleanup();
        return res;
    }

    cleanup();
    return loadFromPixels(
        static_cast<int>(w),
        static_cast<int>(h),
        buffer.data(),
        stride,
        PixelFormat::BGRA32,
        countryCount);
#else
    (void)imagePath;
    (void)countryCount;
    res.error = "MapMask::loadFromFile is currently implemented via WIC on Windows; use loadFromPixels on other platforms.";
    return res;
#endif
}

std::optional<int> MapMask::countryAt(double x, double y, double zoom) const
{
    if (!isLoaded() || zoom <= 0.0) {
        return std::nullopt;
    }
    const double nx = x / zoom;
    const double ny = y / zoom;
    // Match QPointF::toPoint() rounding behavior
    const int ix = static_cast<int>(std::lround(nx));
    const int iy = static_cast<int>(std::lround(ny));
    if (ix < 0 || ix >= m_width || iy < 0 || iy >= m_height) {
        return std::nullopt;
    }
    const int idx = static_cast<int>(m_indices[static_cast<std::size_t>(iy) * static_cast<std::size_t>(m_width) + static_cast<std::size_t>(ix)]);
    if (idx < 0 || idx >= m_countryCount) {
        return std::nullopt;
    }
    return idx;
}

} // namespace ksirk::core
