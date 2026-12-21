#include "map_renderer.hpp"

#include <shlwapi.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>

namespace ksirk::win32 {

namespace {

template <typename T>
void safeRelease(T*& ptr)
{
    if (ptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

D2D1_COLOR_F toColorF(PlayerColor c, float alpha = 1.0f)
{
    return D2D1::ColorF(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, alpha);
}

std::wstring utf8ToWide(const std::string& utf8)
{
    if (utf8.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
    if (needed <= 1) {
        return {};
    }
    std::wstring out(static_cast<std::size_t>(needed - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, out.data(), needed);
    return out;
}

} // namespace

MapRenderer::MapRenderer() = default;

MapRenderer::~MapRenderer()
{
    discardDeviceResources();
    safeRelease(m_badgeFont);
    safeRelease(m_labelFont);
    safeRelease(m_bannerTitleFont);
    safeRelease(m_bannerSubFont);
    safeRelease(m_dwriteFactory);
    safeRelease(m_dashedStroke);
    safeRelease(m_d2dFactory);
}

void MapRenderer::createFonts()
{
    if (!m_dwriteFactory) {
        return;
    }
    safeRelease(m_badgeFont);
    safeRelease(m_labelFont);
    safeRelease(m_bannerTitleFont);
    safeRelease(m_bannerSubFont);

    const float badgePt = 12.0f * m_dpiScale;
    const float labelPt = 11.5f * m_dpiScale;
    const float bannerTitlePt = 15.0f * m_dpiScale;
    const float bannerSubPt = 13.0f * m_dpiScale;

    if (SUCCEEDED(m_dwriteFactory->CreateTextFormat(
            L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, badgePt, L"en-us", &m_badgeFont))
        && m_badgeFont) {
        m_badgeFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        m_badgeFont->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    if (SUCCEEDED(m_dwriteFactory->CreateTextFormat(
            L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, labelPt, L"en-us", &m_labelFont))
        && m_labelFont) {
        m_labelFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        m_labelFont->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    if (SUCCEEDED(m_dwriteFactory->CreateTextFormat(
            L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, bannerTitlePt, L"en-us", &m_bannerTitleFont))
        && m_bannerTitleFont) {
        m_bannerTitleFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        m_bannerTitleFont->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    if (SUCCEEDED(m_dwriteFactory->CreateTextFormat(
            L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, bannerSubPt, L"en-us", &m_bannerSubFont))
        && m_bannerSubFont) {
        m_bannerSubFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        m_bannerSubFont->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
}

void MapRenderer::setDpiScale(float dpiScale)
{
    m_dpiScale = std::clamp(dpiScale, 1.0f, 3.0f);
    createFonts();
}

bool MapRenderer::initialize(HWND hwnd)
{
    m_hwnd = hwnd;

    HRESULT hr = D2D1CreateFactory(
        D2D1_FACTORY_TYPE_SINGLE_THREADED,
        __uuidof(ID2D1Factory6),
        nullptr,
        reinterpret_cast<void**>(&m_d2dFactory));
    if (FAILED(hr) || !m_d2dFactory) {
        return false;
    }

    const float dashes[] = {4.0f, 3.0f};
    m_d2dFactory->CreateStrokeStyle(
        D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
            D2D1_LINE_JOIN_ROUND, 10.0f, D2D1_DASH_STYLE_CUSTOM, 0.0f),
        dashes, 2, &m_dashedStroke);

    hr = DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED,
        __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(&m_dwriteFactory));
    if (FAILED(hr) || !m_dwriteFactory) {
        return false;
    }

    createFonts();
    return ensureDeviceResources();
}

bool MapRenderer::createSwapChainTarget()
{
    if (!m_swapChain || !m_dc) {
        return false;
    }
    safeRelease(m_targetBitmap);

    IDXGISurface* backBuffer = nullptr;
    HRESULT hr = m_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
    if (FAILED(hr) || !backBuffer) {
        return false;
    }

    const D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f,
        96.0f);

    hr = m_dc->CreateBitmapFromDxgiSurface(backBuffer, &props, &m_targetBitmap);
    backBuffer->Release();
    if (FAILED(hr) || !m_targetBitmap) {
        return false;
    }

    m_dc->SetTarget(m_targetBitmap);
    m_dc->SetDpi(96.0f, 96.0f);
    return true;
}

bool MapRenderer::ensureDeviceResources()
{
    if (m_dc && m_swapChain && m_targetBitmap) {
        return true;
    }
    if (!m_hwnd || !m_d2dFactory) {
        return false;
    }

    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    m_clientWidth = static_cast<UINT>(std::max<LONG>(1, rc.right - rc.left));
    m_clientHeight = static_cast<UINT>(std::max<LONG>(1, rc.bottom - rc.top));

    const UINT creationFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    const D3D_FEATURE_LEVEL featureLevels[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0,
    };

    HRESULT hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        creationFlags,
        featureLevels,
        static_cast<UINT>(std::size(featureLevels)),
        D3D11_SDK_VERSION,
        &m_d3dDevice,
        nullptr,
        &m_d3dContext);
    if (FAILED(hr)) {
        // Fallback to WARP software GPU if hardware D3D11 unavailable
        hr = D3D11CreateDevice(
            nullptr,
            D3D_DRIVER_TYPE_WARP,
            nullptr,
            creationFlags,
            featureLevels,
            static_cast<UINT>(std::size(featureLevels)),
            D3D11_SDK_VERSION,
            &m_d3dDevice,
            nullptr,
            &m_d3dContext);
    }
    if (FAILED(hr) || !m_d3dDevice) {
        discardDeviceResources();
        return false;
    }

    IDXGIDevice* dxgiDevice = nullptr;
    hr = m_d3dDevice->QueryInterface(IID_PPV_ARGS(&dxgiDevice));
    if (FAILED(hr) || !dxgiDevice) {
        discardDeviceResources();
        return false;
    }

    hr = m_d2dFactory->CreateDevice(dxgiDevice, &m_d2dDevice);
    if (FAILED(hr) || !m_d2dDevice) {
        dxgiDevice->Release();
        discardDeviceResources();
        return false;
    }

    hr = m_d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &m_dc);
    if (FAILED(hr) || !m_dc) {
        dxgiDevice->Release();
        discardDeviceResources();
        return false;
    }

    IDXGIAdapter* dxgiAdapter = nullptr;
    IDXGIFactory2* dxgiFactory = nullptr;
    hr = dxgiDevice->GetAdapter(&dxgiAdapter);
    if (SUCCEEDED(hr) && dxgiAdapter) {
        hr = dxgiAdapter->GetParent(IID_PPV_ARGS(&dxgiFactory));
    }
    dxgiDevice->Release();
    safeRelease(dxgiAdapter);

    if (FAILED(hr) || !dxgiFactory) {
        safeRelease(dxgiFactory);
        discardDeviceResources();
        return false;
    }

    DXGI_SWAP_CHAIN_DESC1 scDesc{};
    scDesc.Width = m_clientWidth;
    scDesc.Height = m_clientHeight;
    scDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    scDesc.SampleDesc.Count = 1;
    scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scDesc.BufferCount = 2;
    scDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    scDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

    hr = dxgiFactory->CreateSwapChainForHwnd(m_d3dDevice, m_hwnd, &scDesc, nullptr, nullptr, &m_swapChain);
    if (FAILED(hr)) {
        scDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        hr = dxgiFactory->CreateSwapChainForHwnd(m_d3dDevice, m_hwnd, &scDesc, nullptr, nullptr, &m_swapChain);
    }
    dxgiFactory->Release();
    if (FAILED(hr) || !m_swapChain) {
        discardDeviceResources();
        return false;
    }

    if (!createSwapChainTarget()) {
        discardDeviceResources();
        return false;
    }

    hr = m_dc->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), &m_brush);
    if (FAILED(hr)) {
        discardDeviceResources();
        return false;
    }

    reloadSkinDeviceAssets();
    m_overlayDirty = true;
    return true;
}

void MapRenderer::discardDeviceResources()
{
    if (m_dc) {
        m_dc->SetTarget(nullptr);
    }
    safeRelease(m_overlayBitmap);
    safeRelease(m_svgMapCache);
    safeRelease(m_mapSvgDoc);
    safeRelease(m_fallbackMapBitmap);
    safeRelease(m_brush);
    safeRelease(m_targetBitmap);
    safeRelease(m_dc);
    safeRelease(m_d2dDevice);
    safeRelease(m_swapChain);
    safeRelease(m_d3dContext);
    safeRelease(m_d3dDevice);
    m_svgCacheW = 0;
    m_svgCacheH = 0;
}

void MapRenderer::resize(UINT width, UINT height)
{
    if (width == 0 || height == 0) {
        return;
    }
    m_clientWidth = width;
    m_clientHeight = height;
    if (!m_swapChain || !m_dc) {
        return;
    }

    m_dc->SetTarget(nullptr);
    safeRelease(m_targetBitmap);
    const HRESULT hr = m_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr) || !createSwapChainTarget()) {
        discardDeviceResources();
    }
}

ID2D1Bitmap1* MapRenderer::loadBitmapFromFile(const std::filesystem::path& imagePath)
{
    if (!m_dc || imagePath.empty()) {
        return nullptr;
    }

    IWICImagingFactory* wic = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;
    ID2D1Bitmap1* result = nullptr;

    auto cleanup = [&]() {
        safeRelease(converter);
        safeRelease(frame);
        safeRelease(decoder);
        safeRelease(wic);
    };

    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&wic));
    if (FAILED(hr) || !wic) {
        cleanup();
        return nullptr;
    }

    const std::wstring wpath = imagePath.wstring();
    hr = wic->CreateDecoderFromFilename(
        wpath.c_str(),
        nullptr,
        GENERIC_READ,
        WICDecodeMetadataCacheOnLoad,
        &decoder);
    if (FAILED(hr) || !decoder) {
        cleanup();
        return nullptr;
    }

    hr = decoder->GetFrame(0, &frame);
    if (FAILED(hr) || !frame) {
        cleanup();
        return nullptr;
    }

    hr = wic->CreateFormatConverter(&converter);
    if (FAILED(hr) || !converter) {
        cleanup();
        return nullptr;
    }

    hr = converter->Initialize(
        frame,
        GUID_WICPixelFormat32bppPBGRA,
        WICBitmapDitherTypeNone,
        nullptr,
        0.0,
        WICBitmapPaletteTypeCustom);
    if (FAILED(hr)) {
        cleanup();
        return nullptr;
    }

    m_dc->CreateBitmapFromWicBitmap(converter, nullptr, &result);
    cleanup();
    return result;
}

bool MapRenderer::loadMapSvgFromFile(const std::filesystem::path& svgPath)
{
    safeRelease(m_mapSvgDoc);
    safeRelease(m_svgMapCache);
    m_svgCacheW = 0;
    m_svgCacheH = 0;

    if (!m_dc || svgPath.empty()) {
        return false;
    }

    std::error_code ec;
    if (!std::filesystem::exists(svgPath, ec)) {
        return false;
    }

    IStream* stream = nullptr;
    const std::wstring wpath = svgPath.wstring();
    HRESULT hr = SHCreateStreamOnFileEx(wpath.c_str(), STGM_READ | STGM_SHARE_DENY_WRITE, 0, FALSE, nullptr, &stream);
    if (FAILED(hr) || !stream) {
        return false;
    }

    const D2D1_SIZE_F viewport = D2D1::SizeF(
        static_cast<float>(std::max(1, m_maskWidth)),
        static_cast<float>(std::max(1, m_maskHeight)));
    hr = m_dc->CreateSvgDocument(stream, viewport, &m_mapSvgDoc);
    stream->Release();
    if (FAILED(hr) || !m_mapSvgDoc) {
        safeRelease(m_mapSvgDoc);
        return false;
    }

    // Hide every sibling of <g id="map"> inside <g id="layer1"> so ONLY the clean vector world map renders!
    ID2D1SvgElement* layer1 = nullptr;
    if (SUCCEEDED(m_mapSvgDoc->FindElementById(L"layer1", &layer1)) && layer1) {
        ID2D1SvgElement* child = nullptr;
        layer1->GetFirstChild(&child);
        while (child) {
            ID2D1SvgElement* next = nullptr;
            layer1->GetNextChild(child, &next);

            bool isMap = false;
            UINT32 idLen = 0;
            if (SUCCEEDED(child->GetAttributeValueLength(L"id", D2D1_SVG_ATTRIBUTE_STRING_TYPE_ID, &idLen)) && idLen > 0) {
                std::wstring idBuf(idLen + 1, L'\0');
                if (SUCCEEDED(child->GetAttributeValue(L"id", D2D1_SVG_ATTRIBUTE_STRING_TYPE_ID, idBuf.data(), idLen + 1))) {
                    idBuf.resize(idLen);
                    isMap = (idBuf == L"map");
                }
            }
            if (!isMap) {
                child->SetAttributeValue(L"display", D2D1_SVG_DISPLAY_NONE);
            }
            child->Release();
            child = next;
        }
        layer1->Release();
    }

    return true;
}

void MapRenderer::ensureVectorMapCache(const D2D1_RECT_F& dst)
{
    if (!m_dc || !m_mapSvgDoc || !m_targetBitmap) {
        return;
    }
    const UINT targetW = static_cast<UINT>(std::max(1.0f, std::round(dst.right - dst.left)));
    const UINT targetH = static_cast<UINT>(std::max(1.0f, std::round(dst.bottom - dst.top)));
    if (m_svgMapCache && m_svgCacheW == targetW && m_svgCacheH == targetH) {
        return;
    }

    safeRelease(m_svgMapCache);
    const D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f,
        96.0f);

    if (FAILED(m_dc->CreateBitmap(D2D1::SizeU(targetW, targetH), nullptr, 0, &props, &m_svgMapCache))
        || !m_svgMapCache) {
        return;
    }

    // Render pool.svg <g id="map"> at exact native 4K target pixel resolution!
    m_dc->SetTarget(m_svgMapCache);
    m_dc->BeginDraw();
    m_dc->Clear(D2D1::ColorF(0.66f, 0.87f, 0.88f, 1.0f));
    const float sx = static_cast<float>(targetW) / static_cast<float>(std::max(1, m_maskWidth));
    const float sy = static_cast<float>(targetH) / static_cast<float>(std::max(1, m_maskHeight));
    m_dc->SetTransform(D2D1::Matrix3x2F::Scale(sx, sy));
    m_dc->DrawSvgDocument(m_mapSvgDoc);
    m_dc->SetTransform(D2D1::Matrix3x2F::Identity());
    if (FAILED(m_dc->EndDraw())) {
        safeRelease(m_svgMapCache);
    } else {
        m_svgCacheW = targetW;
        m_svgCacheH = targetH;
    }
    m_dc->SetTarget(m_targetBitmap);
}

void MapRenderer::reloadSkinDeviceAssets()
{
    safeRelease(m_fallbackMapBitmap);
    safeRelease(m_svgMapCache);
    safeRelease(m_mapSvgDoc);
    m_svgCacheW = 0;
    m_svgCacheH = 0;

    bool loadedSvg = false;
    if (!m_skinDir.empty()) {
        loadedSvg = loadMapSvgFromFile(m_skinDir / "Images" / "pool.svg");
    }
    if (!loadedSvg && !m_mapImagePath.empty()) {
        m_fallbackMapBitmap = loadBitmapFromFile(m_mapImagePath);
    }
}

bool MapRenderer::loadSkinBitmaps(
    const std::filesystem::path& skinDir,
    const std::filesystem::path& mapImagePath,
    const std::filesystem::path& mapMaskPath,
    int countryCount)
{
    m_skinDir = skinDir;
    m_mapImagePath = mapImagePath;

    auto maskRes = m_mapMask.loadFromFile(mapMaskPath, countryCount);
    if (!maskRes.ok) {
        return false;
    }

    m_maskWidth = m_mapMask.width();
    m_maskHeight = m_mapMask.height();
    m_maskCache.resize(static_cast<std::size_t>(m_maskWidth) * static_cast<std::size_t>(m_maskHeight));
    for (int y = 0; y < m_maskHeight; ++y) {
        for (int x = 0; x < m_maskWidth; ++x) {
            auto idx = m_mapMask.countryAt(static_cast<double>(x), static_cast<double>(y), 1.0);
            m_maskCache[static_cast<std::size_t>(y) * static_cast<std::size_t>(m_maskWidth) + static_cast<std::size_t>(x)] =
                idx.has_value() ? static_cast<std::uint8_t>(*idx) : 255u;
        }
    }
    m_overlayRgba.resize(static_cast<std::size_t>(m_maskWidth) * static_cast<std::size_t>(m_maskHeight) * 4u);
    m_overlayDirty = true;

    if (!ensureDeviceResources()) {
        return false;
    }
    reloadSkinDeviceAssets();
    return (m_mapSvgDoc != nullptr || m_fallbackMapBitmap != nullptr);
}

D2D1_RECT_F MapRenderer::computeMapDestRect() const
{
    const float rtW = static_cast<float>(std::max<UINT>(1, m_clientWidth));
    const float rtH = static_cast<float>(std::max<UINT>(1, m_clientHeight));
    const float mapW = static_cast<float>(std::max(1, m_maskWidth));
    const float mapH = static_cast<float>(std::max(1, m_maskHeight));

    const float scaleX = rtW / mapW;
    const float scaleY = rtH / mapH;
    const float scale = std::min(scaleX, scaleY);

    const float drawW = mapW * scale;
    const float drawH = mapH * scale;
    const float offsetX = (rtW - drawW) * 0.5f;
    const float offsetY = (rtH - drawH) * 0.5f;

    return D2D1::RectF(offsetX, offsetY, offsetX + drawW, offsetY + drawH);
}

std::optional<D2D1_POINT_2F> MapRenderer::clientToMap(float clientX, float clientY) const
{
    if (m_maskWidth <= 0 || m_maskHeight <= 0) {
        return std::nullopt;
    }

    const D2D1_RECT_F dst = computeMapDestRect();
    const float drawW = dst.right - dst.left;
    const float drawH = dst.bottom - dst.top;
    if (drawW <= 0.0f || drawH <= 0.0f) {
        return std::nullopt;
    }
    if (clientX < dst.left || clientX >= dst.right || clientY < dst.top || clientY >= dst.bottom) {
        return std::nullopt;
    }

    const float mx = (clientX - dst.left) * static_cast<float>(m_maskWidth) / drawW;
    const float my = (clientY - dst.top) * static_cast<float>(m_maskHeight) / drawH;
    return D2D1::Point2F(mx, my);
}

std::optional<int> MapRenderer::hitTestClient(float clientX, float clientY) const
{
    auto mapPt = clientToMap(clientX, clientY);
    if (!mapPt.has_value()) {
        return std::nullopt;
    }
    return m_mapMask.countryAt(mapPt->x, mapPt->y, 1.0);
}

void MapRenderer::drawNationalityFlag(const std::string& nationality, D2D1_POINT_2F anchor, float scale)
{
    const float fw = 24.0f * scale;
    const float fh = 15.5f * scale;
    const float poleH = 24.0f * scale;

    const float x = anchor.x - fw * 0.35f;
    const float y = anchor.y - poleH;
    const D2D1_RECT_F rc = D2D1::RectF(x, y, x + fw, y + fh);

    m_brush->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.40f));
    m_dc->FillRectangle(D2D1::RectF(x + 2.0f * scale, y + 2.0f * scale, x + fw + 2.0f * scale, y + fh + 2.0f * scale), m_brush);

    m_brush->SetColor(D2D1::ColorF(0.18f, 0.16f, 0.14f, 0.95f));
    m_dc->DrawLine(D2D1::Point2F(x, y - 1.0f * scale), D2D1::Point2F(x, y + poleH), m_brush, 1.9f * scale);
    m_brush->SetColor(D2D1::ColorF(0.95f, 0.80f, 0.25f, 1.0f));
    m_dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y - 1.5f * scale), 2.0f * scale, 2.0f * scale), m_brush);

    if (nationality == "France") {
        const float third = fw / 3.0f;
        m_brush->SetColor(D2D1::ColorF(0.00f, 0.21f, 0.62f));
        m_dc->FillRectangle(D2D1::RectF(x, y, x + third, y + fh), m_brush);
        m_brush->SetColor(D2D1::ColorF(0.98f, 0.98f, 0.98f));
        m_dc->FillRectangle(D2D1::RectF(x + third, y, x + third * 2.0f, y + fh), m_brush);
        m_brush->SetColor(D2D1::ColorF(0.86f, 0.14f, 0.19f));
        m_dc->FillRectangle(D2D1::RectF(x + third * 2.0f, y, x + fw, y + fh), m_brush);
    } else if (nationality == "Italy") {
        const float third = fw / 3.0f;
        m_brush->SetColor(D2D1::ColorF(0.00f, 0.55f, 0.27f));
        m_dc->FillRectangle(D2D1::RectF(x, y, x + third, y + fh), m_brush);
        m_brush->SetColor(D2D1::ColorF(0.98f, 0.98f, 0.98f));
        m_dc->FillRectangle(D2D1::RectF(x + third, y, x + third * 2.0f, y + fh), m_brush);
        m_brush->SetColor(D2D1::ColorF(0.81f, 0.15f, 0.20f));
        m_dc->FillRectangle(D2D1::RectF(x + third * 2.0f, y, x + fw, y + fh), m_brush);
    } else if (nationality == "Belgium") {
        const float third = fw / 3.0f;
        m_brush->SetColor(D2D1::ColorF(0.08f, 0.08f, 0.08f));
        m_dc->FillRectangle(D2D1::RectF(x, y, x + third, y + fh), m_brush);
        m_brush->SetColor(D2D1::ColorF(0.98f, 0.85f, 0.15f));
        m_dc->FillRectangle(D2D1::RectF(x + third, y, x + third * 2.0f, y + fh), m_brush);
        m_brush->SetColor(D2D1::ColorF(0.85f, 0.15f, 0.18f));
        m_dc->FillRectangle(D2D1::RectF(x + third * 2.0f, y, x + fw, y + fh), m_brush);
    } else if (nationality == "Japan") {
        m_brush->SetColor(D2D1::ColorF(0.98f, 0.98f, 0.98f));
        m_dc->FillRectangle(rc, m_brush);
        m_brush->SetColor(D2D1::ColorF(0.76f, 0.05f, 0.18f));
        m_dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + fw * 0.5f, y + fh * 0.5f), fh * 0.30f, fh * 0.30f), m_brush);
    } else if (nationality == "United Kingdom") {
        m_brush->SetColor(D2D1::ColorF(0.01f, 0.13f, 0.41f));
        m_dc->FillRectangle(rc, m_brush);
        m_brush->SetColor(D2D1::ColorF(0.98f, 0.98f, 0.98f));
        m_dc->DrawLine(D2D1::Point2F(x, y), D2D1::Point2F(x + fw, y + fh), m_brush, 2.8f * scale);
        m_dc->DrawLine(D2D1::Point2F(x + fw, y), D2D1::Point2F(x, y + fh), m_brush, 2.8f * scale);
        m_brush->SetColor(D2D1::ColorF(0.80f, 0.08f, 0.17f));
        m_dc->DrawLine(D2D1::Point2F(x, y), D2D1::Point2F(x + fw, y + fh), m_brush, 1.2f * scale);
        m_dc->DrawLine(D2D1::Point2F(x + fw, y), D2D1::Point2F(x, y + fh), m_brush, 1.2f * scale);
        m_brush->SetColor(D2D1::ColorF(0.98f, 0.98f, 0.98f));
        m_dc->FillRectangle(D2D1::RectF(x, y + fh * 0.36f, x + fw, y + fh * 0.64f), m_brush);
        m_dc->FillRectangle(D2D1::RectF(x + fw * 0.40f, y, x + fw * 0.60f, y + fh), m_brush);
        m_brush->SetColor(D2D1::ColorF(0.80f, 0.08f, 0.17f));
        m_dc->FillRectangle(D2D1::RectF(x, y + fh * 0.42f, x + fw, y + fh * 0.58f), m_brush);
        m_dc->FillRectangle(D2D1::RectF(x + fw * 0.44f, y, x + fw * 0.56f, y + fh), m_brush);
    } else if (nationality == "United States") {
        const int stripes = 7;
        const float sh = fh / static_cast<float>(stripes);
        for (int s = 0; s < stripes; ++s) {
            m_brush->SetColor((s % 2 == 0) ? D2D1::ColorF(0.78f, 0.12f, 0.18f) : D2D1::ColorF(0.98f, 0.98f, 0.98f));
            m_dc->FillRectangle(D2D1::RectF(x, y + sh * s, x + fw, y + sh * (s + 1)), m_brush);
        }
        const float cw = fw * 0.45f;
        const float ch = fh * 0.56f;
        m_brush->SetColor(D2D1::ColorF(0.06f, 0.18f, 0.46f));
        m_dc->FillRectangle(D2D1::RectF(x, y, x + cw, y + ch), m_brush);
        m_brush->SetColor(D2D1::ColorF(0.98f, 0.98f, 0.98f));
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 4; ++c) {
                const float sx = x + cw * (0.16f + 0.22f * c);
                const float sy = y + ch * (0.22f + 0.28f * r);
                m_dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), 0.7f * scale, 0.7f * scale), m_brush);
            }
        }
    } else {
        m_brush->SetColor(D2D1::ColorF(0.6f, 0.6f, 0.6f));
        m_dc->FillRectangle(rc, m_brush);
    }

    m_brush->SetColor(D2D1::ColorF(0.10f, 0.10f, 0.12f, 0.90f));
    m_dc->DrawRectangle(rc, m_brush, 1.0f * scale);
}

void MapRenderer::drawVectorCannon(D2D1_POINT_2F c, PlayerColor accent, float s)
{
    // Ground shadow
    m_brush->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.35f));
    m_dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(c.x, c.y + 6.5f * s), 13.5f * s, 3.0f * s), m_brush);

    // Wooden trail carriage
    m_brush->SetColor(D2D1::ColorF(0.45f, 0.28f, 0.14f, 1.0f));
    m_dc->DrawLine(D2D1::Point2F(c.x - 12.5f * s, c.y + 5.0f * s), D2D1::Point2F(c.x + 2.0f * s, c.y + 1.0f * s), m_brush, 3.2f * s);
    m_brush->SetColor(D2D1::ColorF(0.15f, 0.10f, 0.06f, 1.0f));
    m_dc->DrawLine(D2D1::Point2F(c.x - 13.0f * s, c.y + 5.2f * s), D2D1::Point2F(c.x - 10.5f * s, c.y + 5.2f * s), m_brush, 2.2f * s);

    // Cannon barrel (tilted slightly upward right, classic bronze/dark iron + player stripe)
    const D2D1_POINT_2F breech = D2D1::Point2F(c.x - 6.0f * s, c.y - 1.0f * s);
    const D2D1_POINT_2F muzzle = D2D1::Point2F(c.x + 12.5f * s, c.y - 5.2f * s);
    m_brush->SetColor(D2D1::ColorF(0.95f, 0.95f, 0.95f, 0.88f));
    m_dc->DrawLine(breech, muzzle, m_brush, 6.8f * s); // Crisp light rim
    m_brush->SetColor(D2D1::ColorF(0.14f, 0.24f, 0.22f, 1.0f));
    m_dc->DrawLine(breech, muzzle, m_brush, 5.2f * s);
    // Breech knob & muzzle ring
    m_brush->SetColor(D2D1::ColorF(0.82f, 0.66f, 0.20f, 1.0f));
    m_dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(c.x - 7.5f * s, c.y - 0.5f * s), 2.2f * s, 2.2f * s), m_brush);
    m_brush->SetColor(toColorF(accent, 1.0f));
    m_dc->DrawLine(D2D1::Point2F(c.x + 2.0f * s, c.y - 2.8f * s), D2D1::Point2F(c.x + 5.5f * s, c.y - 3.6f * s), m_brush, 4.6f * s);

    // Spoked wheel
    const D2D1_POINT_2F hub = D2D1::Point2F(c.x + 1.0f * s, c.y + 2.2f * s);
    const float wr = 5.4f * s;
    m_brush->SetColor(D2D1::ColorF(0.55f, 0.34f, 0.16f, 1.0f));
    m_dc->DrawEllipse(D2D1::Ellipse(hub, wr, wr), m_brush, 2.0f * s);
    m_brush->SetColor(D2D1::ColorF(0.15f, 0.12f, 0.10f, 1.0f));
    m_dc->DrawEllipse(D2D1::Ellipse(hub, wr + 0.6f * s, wr + 0.6f * s), m_brush, 0.9f * s);
    m_dc->DrawLine(D2D1::Point2F(hub.x - wr, hub.y), D2D1::Point2F(hub.x + wr, hub.y), m_brush, 1.0f * s);
    m_dc->DrawLine(D2D1::Point2F(hub.x, hub.y - wr), D2D1::Point2F(hub.x, hub.y + wr), m_brush, 1.0f * s);
    m_brush->SetColor(D2D1::ColorF(0.88f, 0.72f, 0.22f, 1.0f));
    m_dc->FillEllipse(D2D1::Ellipse(hub, 1.7f * s, 1.7f * s), m_brush);
}

void MapRenderer::drawVectorCavalry(D2D1_POINT_2F c, PlayerColor accent, float s)
{
    // Ground shadow
    m_brush->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.35f));
    m_dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(c.x, c.y + 10.5f * s), 12.0f * s, 3.0f * s), m_brush);

    // Horse legs
    m_brush->SetColor(D2D1::ColorF(0.36f, 0.20f, 0.09f, 1.0f));
    m_dc->DrawLine(D2D1::Point2F(c.x - 6.0f * s, c.y + 3.0f * s), D2D1::Point2F(c.x - 9.0f * s, c.y + 10.0f * s), m_brush, 2.1f * s);
    m_dc->DrawLine(D2D1::Point2F(c.x - 3.0f * s, c.y + 3.5f * s), D2D1::Point2F(c.x - 4.0f * s, c.y + 10.0f * s), m_brush, 2.1f * s);
    m_dc->DrawLine(D2D1::Point2F(c.x + 5.0f * s, c.y + 3.0f * s), D2D1::Point2F(c.x + 8.5f * s, c.y + 9.5f * s), m_brush, 2.1f * s);
    m_dc->DrawLine(D2D1::Point2F(c.x + 3.0f * s, c.y + 3.0f * s), D2D1::Point2F(c.x + 4.5f * s, c.y + 10.0f * s), m_brush, 2.1f * s);

    // Horse tail
    m_brush->SetColor(D2D1::ColorF(0.18f, 0.10f, 0.05f, 1.0f));
    m_dc->DrawLine(D2D1::Point2F(c.x - 8.5f * s, c.y + 0.5f * s), D2D1::Point2F(c.x - 13.0f * s, c.y + 5.5f * s), m_brush, 2.2f * s);

    // Horse body & neck & head
    const D2D1_ELLIPSE body = D2D1::Ellipse(D2D1::Point2F(c.x - 0.5f * s, c.y + 1.5f * s), 8.5f * s, 4.4f * s);
    m_brush->SetColor(D2D1::ColorF(0.98f, 0.98f, 0.98f, 0.85f));
    m_dc->DrawEllipse(body, m_brush, 1.8f * s);
    m_brush->SetColor(D2D1::ColorF(0.55f, 0.30f, 0.13f, 1.0f));
    m_dc->FillEllipse(body, m_brush);
    m_dc->DrawLine(D2D1::Point2F(c.x + 5.5f * s, c.y + 0.0f * s), D2D1::Point2F(c.x + 9.5f * s, c.y - 6.0f * s), m_brush, 4.2f * s);
    m_dc->DrawLine(D2D1::Point2F(c.x + 9.0f * s, c.y - 6.0f * s), D2D1::Point2F(c.x + 13.0f * s, c.y - 4.2f * s), m_brush, 3.0f * s);

    // Saddle cloth & rider torso in player color
    m_brush->SetColor(toColorF(accent, 1.0f));
    m_dc->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(c.x - 3.8f * s, c.y - 9.0f * s, c.x + 2.8f * s, c.y + 1.5f * s), 2.0f * s, 2.0f * s),
        m_brush);
    m_brush->SetColor(D2D1::ColorF(0.12f, 0.12f, 0.14f, 0.90f));
    m_dc->DrawRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(c.x - 3.8f * s, c.y - 9.0f * s, c.x + 2.8f * s, c.y + 1.5f * s), 2.0f * s, 2.0f * s),
        m_brush, 1.0f * s);

    // Rider head + shako helmet + raised saber
    m_brush->SetColor(D2D1::ColorF(0.96f, 0.82f, 0.68f, 1.0f));
    m_dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(c.x - 0.5f * s, c.y - 11.2f * s), 2.6f * s, 2.6f * s), m_brush);
    m_brush->SetColor(D2D1::ColorF(0.12f, 0.14f, 0.20f, 1.0f));
    m_dc->FillRectangle(D2D1::RectF(c.x - 3.0f * s, c.y - 15.6f * s, c.x + 2.0f * s, c.y - 12.6f * s), m_brush);
    m_brush->SetColor(D2D1::ColorF(0.92f, 0.94f, 0.98f, 1.0f));
    m_dc->DrawLine(D2D1::Point2F(c.x + 2.0f * s, c.y - 6.0f * s), D2D1::Point2F(c.x + 9.0f * s, c.y - 14.5f * s), m_brush, 1.6f * s);
}

void MapRenderer::drawVectorInfantry(D2D1_POINT_2F c, PlayerColor accent, float s)
{
    // Ground shadow
    m_brush->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.35f));
    m_dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(c.x, c.y + 9.5f * s), 6.5f * s, 2.3f * s), m_brush);

    // Legs / boots
    m_brush->SetColor(D2D1::ColorF(0.16f, 0.18f, 0.22f, 1.0f));
    m_dc->DrawLine(D2D1::Point2F(c.x - 2.0f * s, c.y + 2.0f * s), D2D1::Point2F(c.x - 2.8f * s, c.y + 9.0f * s), m_brush, 2.4f * s);
    m_dc->DrawLine(D2D1::Point2F(c.x + 2.0f * s, c.y + 2.0f * s), D2D1::Point2F(c.x + 2.8f * s, c.y + 9.0f * s), m_brush, 2.4f * s);

    // Uniform coat in player color with crisp white cross-belt
    const D2D1_ROUNDED_RECT torso = D2D1::RoundedRect(
        D2D1::RectF(c.x - 4.2f * s, c.y - 5.2f * s, c.x + 4.2f * s, c.y + 3.0f * s), 2.0f * s, 2.0f * s);
    m_brush->SetColor(toColorF(accent, 1.0f));
    m_dc->FillRoundedRectangle(torso, m_brush);
    m_brush->SetColor(D2D1::ColorF(0.98f, 0.98f, 0.98f, 0.92f));
    m_dc->DrawLine(D2D1::Point2F(c.x - 3.2f * s, c.y - 4.4f * s), D2D1::Point2F(c.x + 3.2f * s, c.y + 2.0f * s), m_brush, 1.2f * s);
    m_dc->DrawLine(D2D1::Point2F(c.x + 3.2f * s, c.y - 4.4f * s), D2D1::Point2F(c.x - 3.2f * s, c.y + 2.0f * s), m_brush, 1.2f * s);
    m_brush->SetColor(D2D1::ColorF(0.10f, 0.10f, 0.12f, 0.90f));
    m_dc->DrawRoundedRectangle(torso, m_brush, 1.1f * s);

    // Head + tall Napoleonic shako hat
    m_brush->SetColor(D2D1::ColorF(0.96f, 0.82f, 0.68f, 1.0f));
    m_dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(c.x, c.y - 7.6f * s), 2.8f * s, 2.8f * s), m_brush);
    m_brush->SetColor(D2D1::ColorF(0.12f, 0.14f, 0.20f, 1.0f));
    m_dc->FillRectangle(D2D1::RectF(c.x - 2.8f * s, c.y - 12.8f * s, c.x + 2.8f * s, c.y - 9.2f * s), m_brush);
    m_brush->SetColor(D2D1::ColorF(0.95f, 0.82f, 0.25f, 1.0f));
    m_dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(c.x, c.y - 13.4f * s), 1.4f * s, 1.4f * s), m_brush);

    // Musket + bayonet
    m_brush->SetColor(D2D1::ColorF(0.42f, 0.25f, 0.12f, 1.0f));
    m_dc->DrawLine(D2D1::Point2F(c.x + 4.8f * s, c.y + 5.5f * s), D2D1::Point2F(c.x + 5.8f * s, c.y - 8.5f * s), m_brush, 1.6f * s);
    m_brush->SetColor(D2D1::ColorF(0.86f, 0.90f, 0.95f, 1.0f));
    m_dc->DrawLine(D2D1::Point2F(c.x + 5.8f * s, c.y - 8.5f * s), D2D1::Point2F(c.x + 6.1f * s, c.y - 13.5f * s), m_brush, 1.2f * s);
}

void MapRenderer::drawDie(D2D1_RECT_F rc, int value, bool isAttacker, int outcomeSign)
{
    const float w = rc.right - rc.left;
    const float h = rc.bottom - rc.top;
    const float rad = w * 0.18f;

    m_brush->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.45f));
    m_dc->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(rc.left + 2.5f, rc.top + 3.0f, rc.right + 2.5f, rc.bottom + 3.0f), rad, rad),
        m_brush);

    m_brush->SetColor(isAttacker
        ? D2D1::ColorF(0.80f, 0.13f, 0.15f, 1.0f)
        : D2D1::ColorF(0.13f, 0.36f, 0.76f, 1.0f));
    const D2D1_ROUNDED_RECT dieBox = D2D1::RoundedRect(rc, rad, rad);
    m_dc->FillRoundedRectangle(dieBox, m_brush);

    if (outcomeSign > 0) {
        m_brush->SetColor(D2D1::ColorF(0.35f, 0.98f, 0.45f, 1.0f));
        m_dc->DrawRoundedRectangle(dieBox, m_brush, 2.8f * m_dpiScale);
    } else if (outcomeSign < 0) {
        m_brush->SetColor(D2D1::ColorF(0.55f, 0.55f, 0.60f, 0.85f));
        m_dc->DrawRoundedRectangle(dieBox, m_brush, 1.5f * m_dpiScale);
    } else {
        m_brush->SetColor(D2D1::ColorF(0.95f, 0.95f, 0.95f, 0.85f));
        m_dc->DrawRoundedRectangle(dieBox, m_brush, 1.5f * m_dpiScale);
    }

    const float pipR = w * 0.095f;
    const float lx = rc.left + w * 0.27f;
    const float cx = rc.left + w * 0.50f;
    const float rx = rc.left + w * 0.73f;
    const float ty = rc.top + h * 0.27f;
    const float cy = rc.top + h * 0.50f;
    const float by = rc.top + h * 0.73f;

    m_brush->SetColor(D2D1::ColorF(0.99f, 0.99f, 0.99f, 1.0f));
    auto pip = [&](float px, float py) {
        m_dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(px, py), pipR, pipR), m_brush);
    };

    switch (value) {
    case 1: pip(cx, cy); break;
    case 2: pip(lx, ty); pip(rx, by); break;
    case 3: pip(lx, ty); pip(cx, cy); pip(rx, by); break;
    case 4: pip(lx, ty); pip(rx, ty); pip(lx, by); pip(rx, by); break;
    case 5: pip(lx, ty); pip(rx, ty); pip(cx, cy); pip(lx, by); pip(rx, by); break;
    case 6: pip(lx, ty); pip(rx, ty); pip(lx, cy); pip(rx, cy); pip(lx, by); pip(rx, by); break;
    default: break;
    }
}

void MapRenderer::drawBattleBanner(const ksirk::core::GameEngine& engine, const BattleBannerState& b)
{
    if (!b.active || !m_dc || !m_bannerTitleFont || !m_bannerSubFont) {
        return;
    }
    const float rtW = static_cast<float>(std::max<UINT>(1, m_clientWidth));
    const float cardW = std::min(rtW - 24.0f * m_dpiScale, 460.0f * m_dpiScale);
    const float cardH = 128.0f * m_dpiScale;
    const float x0 = (rtW - cardW) * 0.5f;
    const float y0 = 14.0f * m_dpiScale;
    const D2D1_RECT_F cardRc = D2D1::RectF(x0, y0, x0 + cardW, y0 + cardH);
    const D2D1_ROUNDED_RECT rounded = D2D1::RoundedRect(cardRc, 10.0f * m_dpiScale, 10.0f * m_dpiScale);

    m_brush->SetColor(D2D1::ColorF(0.07f, 0.09f, 0.14f, 0.92f));
    m_dc->FillRoundedRectangle(rounded, m_brush);

    m_brush->SetColor(b.conquered
        ? D2D1::ColorF(1.0f, 0.84f, 0.22f, 0.98f)
        : D2D1::ColorF(0.65f, 0.72f, 0.82f, 0.85f));
    m_dc->DrawRoundedRectangle(rounded, m_brush, 2.0f * m_dpiScale);

    std::wstring fromName = (b.fromCountryIndex >= 0 && static_cast<std::size_t>(b.fromCountryIndex) < engine.world().countries.size())
        ? utf8ToWide(engine.world().countries[static_cast<std::size_t>(b.fromCountryIndex)].name) : L"Attacker";
    std::wstring toName = (b.toCountryIndex >= 0 && static_cast<std::size_t>(b.toCountryIndex) < engine.world().countries.size())
        ? utf8ToWide(engine.world().countries[static_cast<std::size_t>(b.toCountryIndex)].name) : L"Defender";
    std::wstring header = fromName + L"   vs   " + toName;

    m_brush->SetColor(D2D1::ColorF(0.98f, 0.98f, 1.0f, 1.0f));
    m_dc->DrawText(
        header.c_str(), static_cast<UINT32>(header.size()), m_bannerTitleFont,
        D2D1::RectF(x0 + 10.0f * m_dpiScale, y0 + 6.0f * m_dpiScale, x0 + cardW - 10.0f * m_dpiScale, y0 + 30.0f * m_dpiScale),
        m_brush);

    int nAtk = 0;
    for (int d : b.attackerDice) if (d > 0) ++nAtk;
    int nDef = 0;
    for (int d : b.defenderDice) if (d > 0) ++nDef;

    const float dieSize = 36.0f * m_dpiScale;
    const float dieGap = 9.0f * m_dpiScale;
    const float vsGap = 42.0f * m_dpiScale;
    const float atkW = nAtk * dieSize + std::max(0, nAtk - 1) * dieGap;
    const float defW = nDef * dieSize + std::max(0, nDef - 1) * dieGap;
    const float totalW = atkW + vsGap + defW;
    float curX = x0 + (cardW - totalW) * 0.5f;
    const float dieY = y0 + 38.0f * m_dpiScale;

    for (int i = 0; i < nAtk; ++i) {
        int sign = 0;
        if (i < nDef) {
            sign = (b.attackerDice[static_cast<std::size_t>(i)] > b.defenderDice[static_cast<std::size_t>(i)]) ? +1 : -1;
        }
        drawDie(D2D1::RectF(curX, dieY, curX + dieSize, dieY + dieSize), b.attackerDice[static_cast<std::size_t>(i)], true, sign);
        curX += dieSize + dieGap;
    }

    const float vsX = curX - dieGap;
    m_brush->SetColor(D2D1::ColorF(0.85f, 0.88f, 0.94f, 0.90f));
    const std::wstring vsStr = L"VS";
    m_dc->DrawText(vsStr.c_str(), static_cast<UINT32>(vsStr.size()), m_bannerSubFont,
        D2D1::RectF(vsX, dieY, vsX + vsGap, dieY + dieSize), m_brush);
    curX = vsX + vsGap;

    for (int i = 0; i < nDef; ++i) {
        int sign = 0;
        if (i < nAtk) {
            sign = (b.defenderDice[static_cast<std::size_t>(i)] >= b.attackerDice[static_cast<std::size_t>(i)]) ? +1 : -1;
        }
        drawDie(D2D1::RectF(curX, dieY, curX + dieSize, dieY + dieSize), b.defenderDice[static_cast<std::size_t>(i)], false, sign);
        curX += dieSize + dieGap;
    }

    std::wostringstream outStr;
    if (b.conquered) {
        outStr << L"CONQUERED!  (Attacker -" << b.attackerLosses << L", Defender -" << b.defenderLosses << L")";
        m_brush->SetColor(D2D1::ColorF(1.0f, 0.88f, 0.30f, 1.0f));
    } else {
        outStr << L"Outcome:  Attacker -" << b.attackerLosses << L"   |   Defender -" << b.defenderLosses;
        if (b.autoAttackRunning) {
            outStr << L"   [Auto-Attack...]";
        }
        m_brush->SetColor(D2D1::ColorF(0.92f, 0.95f, 1.0f, 0.98f));
    }
    const std::wstring outcomeW = outStr.str();
    m_dc->DrawText(
        outcomeW.c_str(), static_cast<UINT32>(outcomeW.size()), m_bannerSubFont,
        D2D1::RectF(x0 + 10.0f * m_dpiScale, y0 + 84.0f * m_dpiScale, x0 + cardW - 10.0f * m_dpiScale, y0 + cardH - 6.0f * m_dpiScale),
        m_brush);
}

void MapRenderer::rebuildOverlayBitmap(const ksirk::core::GameEngine& engine, const RenderViewState& view)
{
    if (!m_dc || m_maskWidth <= 0 || m_maskHeight <= 0 || m_maskCache.empty()) {
        return;
    }

    const auto& countries = engine.countries();
    const std::size_t countryCount = countries.size();
    const int curPid = engine.currentPlayerId();
    const auto phase = engine.phase();
    const bool isHumanClaim = (phase == ksirk::core::GamePhase::ClaimCountries)
        && curPid >= 0
        && static_cast<std::size_t>(curPid) < engine.players().size()
        && !engine.players()[static_cast<std::size_t>(curPid)].isAI;
    const bool isHumanPlacement = (phase == ksirk::core::GamePhase::InitialDistribution
        || phase == ksirk::core::GamePhase::DistributeArmies)
        && curPid >= 0
        && static_cast<std::size_t>(curPid) < engine.players().size()
        && !engine.players()[static_cast<std::size_t>(curPid)].isAI;
    const int activeSource = view.isDragging ? view.dragFromCountry : view.selectedCountry;

    std::vector<std::array<std::uint8_t, 4>> palette(256, {0, 0, 0, 0});

    for (std::size_t i = 0; i < countryCount && i < 255; ++i) {
        const int idx = static_cast<int>(i);
        const int ownerId = countries[i].ownerPlayerId;
        PlayerColor base = (ownerId >= 0) ? getPlayerColor(ownerId) : PlayerColor{215, 225, 235};
        std::uint8_t alpha = (ownerId >= 0) ? 46 : 28;

        if (isHumanClaim && ownerId < 0) {
            base = (idx == view.hoveredCountry) ? PlayerColor{80, 230, 120} : PlayerColor{235, 240, 245};
            alpha = (idx == view.hoveredCountry) ? 145 : 38;
        } else if (isHumanPlacement && ownerId == curPid) {
            alpha = (idx == view.hoveredCountry) ? 148 : 98;
        } else if (idx == activeSource) {
            base = {255, 224, 64};
            alpha = 135;
        } else if (activeSource >= 0 && engine.canAttack(activeSource, idx)) {
            base = {255, 64, 64};
            alpha = (idx == view.hoveredCountry) ? 175 : 122;
        } else if (activeSource >= 0 && engine.canShift(activeSource, idx)) {
            base = {48, 220, 255};
            alpha = (idx == view.hoveredCountry) ? 175 : 108;
        } else if (idx == view.hoveredCountry) {
            alpha = 108;
        }

        const auto premul = [alpha](std::uint8_t ch) -> std::uint8_t {
            return static_cast<std::uint8_t>((static_cast<unsigned int>(ch) * alpha + 127u) / 255u);
        };
        palette[i] = {premul(base.b), premul(base.g), premul(base.r), alpha};
    }

    const std::size_t totalPixels = static_cast<std::size_t>(m_maskWidth) * static_cast<std::size_t>(m_maskHeight);
    std::uint8_t* dst = m_overlayRgba.data();
    for (std::size_t p = 0; p < totalPixels; ++p) {
        const auto& c = palette[m_maskCache[p]];
        dst[p * 4 + 0] = c[0];
        dst[p * 4 + 1] = c[1];
        dst[p * 4 + 2] = c[2];
        dst[p * 4 + 3] = c[3];
    }

    const D2D1_SIZE_U size = D2D1::SizeU(
        static_cast<UINT32>(m_maskWidth),
        static_cast<UINT32>(m_maskHeight));

    if (!m_overlayBitmap) {
        const D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f,
            96.0f);
        m_dc->CreateBitmap(size, m_overlayRgba.data(), static_cast<UINT32>(m_maskWidth * 4), &props, &m_overlayBitmap);
    } else {
        const D2D1_RECT_U rect = D2D1::RectU(0, 0, static_cast<UINT32>(m_maskWidth), static_cast<UINT32>(m_maskHeight));
        m_overlayBitmap->CopyFromMemory(&rect, m_overlayRgba.data(), static_cast<UINT32>(m_maskWidth * 4));
    }

    m_overlayDirty = false;
    m_lastHovered = view.hoveredCountry;
    m_lastSelected = view.selectedCountry;
    m_lastDragging = view.isDragging;
}

void MapRenderer::render(const ksirk::core::GameEngine& engine, const RenderViewState& view)
{
    if (!ensureDeviceResources()) {
        return;
    }

    const D2D1_RECT_F dst = computeMapDestRect();
    if (m_mapSvgDoc) {
        ensureVectorMapCache(dst);
    }

    if (m_overlayDirty
        || view.hoveredCountry != m_lastHovered
        || view.selectedCountry != m_lastSelected
        || view.isDragging != m_lastDragging) {
        rebuildOverlayBitmap(engine, view);
    }

    m_dc->SetTarget(m_targetBitmap);
    m_dc->BeginDraw();
    m_dc->SetTransform(D2D1::Matrix3x2F::Identity());
    m_dc->Clear(D2D1::ColorF(0.11f, 0.14f, 0.19f));

    const float drawW = dst.right - dst.left;
    const float drawH = dst.bottom - dst.top;
    const float mapW = static_cast<float>(std::max(1, m_maskWidth));
    const float mapH = static_cast<float>(std::max(1, m_maskHeight));
    const float scaleX = drawW / mapW;
    const float scaleY = drawH / mapH;
    const float mapScale = std::max(0.75f, std::min(scaleX, scaleY));

    auto mapToScreen = [&](double mx, double my) -> D2D1_POINT_2F {
        return D2D1::Point2F(
            dst.left + static_cast<float>(mx) * scaleX,
            dst.top + static_cast<float>(my) * scaleY);
    };

    // Draw crisp GPU vector-rendered pool.svg map (at exact 4K native resolution!)
    if (m_svgMapCache) {
        m_dc->DrawBitmap(m_svgMapCache, dst, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    } else if (m_fallbackMapBitmap) {
        m_dc->DrawBitmap(m_fallbackMapBitmap, dst, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
    if (m_overlayBitmap) {
        m_dc->DrawBitmap(m_overlayBitmap, dst, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }

    const auto& world = engine.world();
    const auto& countries = engine.countries();
    const auto& players = engine.players();

    const int activeSource = view.isDragging ? view.dragFromCountry : view.selectedCountry;

    // Dashed border connection lines from active source to BOTH valid attack (red) and fortify/move (cyan) neighbors
    if (activeSource >= 0 && static_cast<std::size_t>(activeSource) < world.countries.size()) {
        const auto pSrc = mapToScreen(
            world.countries[static_cast<std::size_t>(activeSource)].centralPoint.x,
            world.countries[static_cast<std::size_t>(activeSource)].centralPoint.y);
        for (int nbIdx : world.countries[static_cast<std::size_t>(activeSource)].neighbourIndices) {
            const bool canAtk = engine.canAttack(activeSource, nbIdx);
            const bool canSft = engine.canShift(activeSource, nbIdx);
            if (!canAtk && !canSft) {
                continue;
            }
            const auto pDst = mapToScreen(
                world.countries[static_cast<std::size_t>(nbIdx)].centralPoint.x,
                world.countries[static_cast<std::size_t>(nbIdx)].centralPoint.y);
            m_brush->SetColor(canAtk
                ? D2D1::ColorF(1.0f, 0.25f, 0.25f, 0.88f)
                : D2D1::ColorF(0.18f, 0.90f, 1.0f, 0.85f));
            m_dc->DrawLine(pSrc, pDst, m_brush, 2.8f * m_dpiScale, m_dashedStroke);
        }
    }

    // Live drag-to-attack (red) OR drag-to-move-troops (cyan) arrow
    if (view.isDragging && view.dragFromCountry >= 0
        && static_cast<std::size_t>(view.dragFromCountry) < world.countries.size()) {
        const auto p1 = mapToScreen(
            world.countries[static_cast<std::size_t>(view.dragFromCountry)].centralPoint.x,
            world.countries[static_cast<std::size_t>(view.dragFromCountry)].centralPoint.y);
        const auto p2 = D2D1::Point2F(view.dragCursorX, view.dragCursorY);

        const bool validAttackHover = (view.hoveredCountry >= 0
            && engine.canAttack(view.dragFromCountry, view.hoveredCountry));
        const bool validShiftHover = (view.hoveredCountry >= 0
            && engine.canShift(view.dragFromCountry, view.hoveredCountry));

        if (validAttackHover) m_brush->SetColor(D2D1::ColorF(1.0f, 0.20f, 0.20f, 0.96f));
        else if (validShiftHover) m_brush->SetColor(D2D1::ColorF(0.18f, 0.94f, 1.0f, 0.96f));
        else m_brush->SetColor(D2D1::ColorF(1.0f, 0.88f, 0.25f, 0.85f));

        m_dc->DrawLine(p1, p2, m_brush, 4.0f * m_dpiScale);
        const float dx = p2.x - p1.x;
        const float dy = p2.y - p1.y;
        const float len = std::hypot(dx, dy);
        if (len > 14.0f) {
            const float ux = dx / len;
            const float uy = dy / len;
            const float headLen = 14.0f * m_dpiScale;
            const float headW = 7.0f * m_dpiScale;
            m_dc->DrawLine(p2, D2D1::Point2F(p2.x - ux * headLen - uy * headW, p2.y - uy * headLen + ux * headW), m_brush, 3.5f * m_dpiScale);
            m_dc->DrawLine(p2, D2D1::Point2F(p2.x - ux * headLen + uy * headW, p2.y - uy * headLen - ux * headW), m_brush, 3.5f * m_dpiScale);
        }
    }

    // Active battle arrow
    if (view.battleFromCountry >= 0 && view.battleToCountry >= 0
        && static_cast<std::size_t>(view.battleFromCountry) < world.countries.size()
        && static_cast<std::size_t>(view.battleToCountry) < world.countries.size()) {
        const auto p1 = mapToScreen(
            world.countries[static_cast<std::size_t>(view.battleFromCountry)].centralPoint.x,
            world.countries[static_cast<std::size_t>(view.battleFromCountry)].centralPoint.y);
        const auto p2 = mapToScreen(
            world.countries[static_cast<std::size_t>(view.battleToCountry)].centralPoint.x,
            world.countries[static_cast<std::size_t>(view.battleToCountry)].centralPoint.y);

        m_brush->SetColor(D2D1::ColorF(0.98f, 0.16f, 0.16f, 0.94f));
        m_dc->DrawLine(p1, p2, m_brush, 4.5f * m_dpiScale);
        const float dx = p2.x - p1.x;
        const float dy = p2.y - p1.y;
        const float len = std::hypot(dx, dy);
        if (len > 14.0f) {
            const float ux = dx / len;
            const float uy = dy / len;
            const float headLen = 15.0f * m_dpiScale;
            const float headW = 7.5f * m_dpiScale;
            m_dc->DrawLine(p2, D2D1::Point2F(p2.x - ux * headLen - uy * headW, p2.y - uy * headLen + ux * headW), m_brush, 3.8f * m_dpiScale);
            m_dc->DrawLine(p2, D2D1::Point2F(p2.x - ux * headLen + uy * headW, p2.y - uy * headLen - ux * headW), m_brush, 3.8f * m_dpiScale);
        }
    }

    const int curPid = engine.currentPlayerId();
    const auto phase = engine.phase();
    const bool isHumanPlacement = (phase == ksirk::core::GamePhase::InitialDistribution
        || phase == ksirk::core::GamePhase::DistributeArmies)
        && curPid >= 0
        && static_cast<std::size_t>(curPid) < players.size()
        && !players[static_cast<std::size_t>(curPid)].isAI;

    // Pass 1 & 2: Cohesive per-country Garrison Cluster anchored cleanly at each country's
    // verified interior centralPoint (41/41 inside their own territory on map-mask.png!),
    // so flags and Cannon/Cavalry/Infantry pieces NEVER spill onto neighboring countries.
    for (std::size_t i = 0; i < countries.size() && i < world.countries.size(); ++i) {
        const int idx = static_cast<int>(i);
        const auto& cDef = world.countries[i];
        const auto& cSt = countries[i];
        const D2D1_POINT_2F center = mapToScreen(cDef.centralPoint.x, cDef.centralPoint.y);

        if (cSt.ownerPlayerId < 0) {
            const float r = 11.5f * m_dpiScale;
            const D2D1_ELLIPSE el = D2D1::Ellipse(center, r, r);
            m_brush->SetColor(idx == view.hoveredCountry
                ? D2D1::ColorF(0.22f, 0.78f, 0.38f, 0.96f)
                : D2D1::ColorF(0.24f, 0.30f, 0.38f, 0.85f));
            m_dc->FillEllipse(el, m_brush);
            m_brush->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.92f));
            m_dc->DrawEllipse(el, m_brush, 1.5f * m_dpiScale);
            if (m_badgeFont) {
                m_dc->DrawText(L"?", 1, m_badgeFont,
                    D2D1::RectF(center.x - r, center.y - r, center.x + r, center.y + r), m_brush);
            }
            continue;
        }

        const PlayerColor accent = getPlayerColor(cSt.ownerPlayerId);

        // Subtle grounded base ring anchoring the garrison visually to THIS country's center
        const bool isTargetAtk = (activeSource >= 0 && engine.canAttack(activeSource, idx));
        const bool isTargetShift = (activeSource >= 0 && engine.canShift(activeSource, idx));
        const bool isHighlighted = (idx == activeSource) || (isHumanPlacement && cSt.ownerPlayerId == curPid)
            || isTargetAtk || isTargetShift || (idx == view.hoveredCountry);

        const float baseRx = (isHighlighted ? 20.0f : 16.0f) * mapScale;
        const float baseRy = (isHighlighted ? 11.5f : 9.0f) * mapScale;
        const D2D1_ELLIPSE baseEl = D2D1::Ellipse(D2D1::Point2F(center.x, center.y + 6.0f * mapScale), baseRx, baseRy);

        m_brush->SetColor(D2D1::ColorF(0.06f, 0.08f, 0.12f, 0.34f));
        m_dc->FillEllipse(baseEl, m_brush);
        if (idx == activeSource || (isHumanPlacement && cSt.ownerPlayerId == curPid)) {
            m_brush->SetColor(D2D1::ColorF(1.0f, 0.90f, 0.22f, 0.95f));
            m_dc->DrawEllipse(baseEl, m_brush, 2.2f * m_dpiScale);
        } else if (isTargetAtk) {
            m_brush->SetColor(D2D1::ColorF(1.0f, 0.22f, 0.22f, 0.95f));
            m_dc->DrawEllipse(baseEl, m_brush, 2.2f * m_dpiScale);
        } else if (isTargetShift) {
            m_brush->SetColor(D2D1::ColorF(0.18f, 0.94f, 1.0f, 0.95f));
            m_dc->DrawEllipse(baseEl, m_brush, 2.2f * m_dpiScale);
        } else {
            m_brush->SetColor(toColorF(accent, 0.72f));
            m_dc->DrawEllipse(baseEl, m_brush, 1.3f * m_dpiScale);
        }

        // Plant the nationality flag right at the left edge of this country's own garrison base
        if (static_cast<std::size_t>(cSt.ownerPlayerId) < players.size()) {
            const D2D1_POINT_2F flagAnchor = D2D1::Point2F(
                center.x - 11.0f * mapScale,
                center.y + 4.0f * mapScale);
            drawNationalityFlag(players[static_cast<std::size_t>(cSt.ownerPlayerId)].nationality, flagAnchor, mapScale * 0.74f);
        }

        // Compact vector army pieces tightly clustered right next to the flag inside this country
        std::uint32_t rem = cSt.armies;
        const std::uint32_t cannons = rem / 10u; rem %= 10u;
        const std::uint32_t cavalry = rem / 5u;  rem %= 5u;
        const std::uint32_t infantry = rem;

        const float pieceScale = mapScale * 0.76f;
        const std::uint32_t visibleCannons = std::min<std::uint32_t>(cannons, 4u);

        // Build compact list of pieces to lay out tightly centered at (center.x + 4, center.y + 2)
        enum class PieceKind { Cannon, Cavalry, Infantry };
        std::vector<PieceKind> pieces;
        pieces.reserve(visibleCannons + cavalry + infantry);
        for (std::uint32_t k = 0; k < visibleCannons; ++k) pieces.push_back(PieceKind::Cannon);
        for (std::uint32_t k = 0; k < cavalry; ++k) pieces.push_back(PieceKind::Cavalry);
        for (std::uint32_t k = 0; k < infantry; ++k) pieces.push_back(PieceKind::Infantry);

        const float stepX = (pieces.size() > 3) ? (6.5f * mapScale) : (8.5f * mapScale);
        const float startX = center.x + 2.0f * mapScale - (static_cast<float>(pieces.size() - 1) * stepX * 0.35f);
        for (std::size_t k = 0; k < pieces.size(); ++k) {
            const float px = startX + static_cast<float>(k) * stepX;
            const float py = center.y + 2.0f * mapScale + ((k % 2 == 1) ? (2.5f * mapScale) : 0.0f);
            const D2D1_POINT_2F pt = D2D1::Point2F(px, py);
            switch (pieces[k]) {
            case PieceKind::Cannon:   drawVectorCannon(pt, accent, pieceScale); break;
            case PieceKind::Cavalry:  drawVectorCavalry(pt, accent, pieceScale); break;
            case PieceKind::Infantry: drawVectorInfantry(pt, accent, pieceScale); break;
            }
        }

        // Optional exact army count pill (if View -> Show Army Numbers is checked, or >40 cannons overflow)
        if (view.showArmyNumbers || cannons > 4u) {
            const float r = 10.0f * m_dpiScale;
            const D2D1_POINT_2F badgePt = D2D1::Point2F(center.x + 15.0f * mapScale, center.y - 10.0f * mapScale);
            const D2D1_ELLIPSE el = D2D1::Ellipse(badgePt, r, r);
            m_brush->SetColor(toColorF(accent, 0.94f));
            m_dc->FillEllipse(el, m_brush);
            m_brush->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.95f));
            m_dc->DrawEllipse(el, m_brush, 1.3f * m_dpiScale);
            if (m_badgeFont) {
                const std::wstring countStr = std::to_wstring(cSt.armies);
                m_dc->DrawText(
                    countStr.c_str(), static_cast<UINT32>(countStr.size()), m_badgeFont,
                    D2D1::RectF(badgePt.x - r, badgePt.y - r, badgePt.x + r, badgePt.y + r), m_brush);
            }
        }
    }

    // Pass 3: Hovered / selected territory name + exact army count pill
    for (int idx : {view.selectedCountry, view.hoveredCountry}) {
        if (idx < 0 || static_cast<std::size_t>(idx) >= world.countries.size()) {
            continue;
        }
        if (idx == view.selectedCountry && view.selectedCountry == view.hoveredCountry) {
            continue;
        }
        if (!m_labelFont) {
            continue;
        }
        const auto& cDef = world.countries[static_cast<std::size_t>(idx)];
        const auto& cSt = countries[static_cast<std::size_t>(idx)];
        const D2D1_POINT_2F center = mapToScreen(cDef.centralPoint.x, cDef.centralPoint.y);

        std::wstring labelW = utf8ToWide(cDef.name);
        if (cSt.ownerPlayerId >= 0) {
            labelW += L" (" + std::to_wstring(cSt.armies) + L")";
        }
        const float boxW = std::max(88.0f * m_dpiScale, static_cast<float>(labelW.size()) * 7.6f * m_dpiScale + 18.0f * m_dpiScale);
        const float boxH = 22.0f * m_dpiScale;
        const D2D1_ROUNDED_RECT labelBox = D2D1::RoundedRect(
            D2D1::RectF(
                center.x - boxW * 0.5f,
                center.y + 18.0f * m_dpiScale,
                center.x + boxW * 0.5f,
                center.y + 18.0f * m_dpiScale + boxH),
            5.0f * m_dpiScale, 5.0f * m_dpiScale);

        m_brush->SetColor(D2D1::ColorF(0.07f, 0.09f, 0.13f, 0.90f));
        m_dc->FillRoundedRectangle(labelBox, m_brush);
        m_brush->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.98f));
        m_dc->DrawText(labelW.c_str(), static_cast<UINT32>(labelW.size()), m_labelFont, labelBox.rect, m_brush);
    }

    // Pass 4: Graphical Battle & Dice Banner
    drawBattleBanner(engine, view.battleBanner);

    const HRESULT hr = m_dc->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        discardDeviceResources();
        return;
    }

    if (m_swapChain) {
        const HRESULT phr = m_swapChain->Present(1, 0);
        if (phr == DXGI_ERROR_DEVICE_REMOVED || phr == DXGI_ERROR_DEVICE_RESET) {
            discardDeviceResources();
        }
    }
}

} // namespace ksirk::win32
