#include "CaramelFont.h"
#include "CaramelGlyphs.h"
#include "DirectWrite.h"
#include <wincodec.h>
#include <algorithm>
#include <vector>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace
{
    using Microsoft::WRL::ComPtr;
    const CaramelGlyphs::Glyph& glyph(wchar_t character)
    {
        const auto first = std::begin(CaramelGlyphs::Table);
        const auto last = std::end(CaramelGlyphs::Table);
        const auto found = std::lower_bound(first, last, static_cast<uint32_t>(character),
            [](const auto& item, uint32_t code) { return item.code < code; });
        if (found != last && found->code == static_cast<uint32_t>(character)) return *found;
        return *std::lower_bound(first, last, uint32_t('?'),
            [](const auto& item, uint32_t code) { return item.code < code; });
    }

    struct Line { size_t first{}, count{}; float width{}; };
    std::vector<Line> lines(std::wstring_view text, float width, float size)
    {
        std::vector<Line> result;
        Line line;
        for (size_t i = 0; i < text.size(); ++i)
        {
            if (text[i] == L'\r') continue;
            const float advance = glyph(text[i]).advance * size / 128.0f;
            if (text[i] == L'\n' || (line.count > 0 && line.width + advance > width))
            {
                result.push_back(line);
                line = {i, 0, 0};
            }
            if (text[i] == L'\n') { line.first = i + 1; continue; }
            line.count = i - line.first + 1;
            line.width += advance;
        }
        result.push_back(line);
        return result;
    }

    float alignedOffset(float available, float used, DWRITE_TEXT_ALIGNMENT alignment)
    {
        if (alignment == DWRITE_TEXT_ALIGNMENT_CENTER) return (available - used) * 0.5f;
        if (alignment == DWRITE_TEXT_ALIGNMENT_TRAILING) return available - used;
        return 0;
    }

    struct Pixels { UINT width{}, height{}; std::vector<BYTE> alpha; HRESULT status{E_FAIL}; };
    Pixels loadPixels()
    {
        Pixels pixels;
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(com) && com != RPC_E_CHANGED_MODE) { pixels.status = com; return pixels; }
        {
            ComPtr<IWICImagingFactory> factory;
            ComPtr<IWICBitmapDecoder> decoder;
            ComPtr<IWICBitmapFrameDecode> frame;
            ComPtr<IWICFormatConverter> converter;
            HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
            if (SUCCEEDED(hr)) hr = factory->CreateDecoderFromFilename(L"assets/font/caramelhop.png", nullptr,
                GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder);
            if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, &frame);
            if (SUCCEEDED(hr)) hr = factory->CreateFormatConverter(&converter);
            if (SUCCEEDED(hr)) hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat8bppGray,
                WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom);
            if (SUCCEEDED(hr)) hr = converter->GetSize(&pixels.width, &pixels.height);
            if (SUCCEEDED(hr))
            {
                pixels.alpha.resize(static_cast<size_t>(pixels.width) * pixels.height);
                hr = converter->CopyPixels(nullptr, pixels.width, static_cast<UINT>(pixels.alpha.size()), pixels.alpha.data());
            }
            pixels.status = hr;
        }
        if (SUCCEEDED(com)) CoUninitialize();
        return pixels;
    }
}

HRESULT CaramelFont::load(ID2D1RenderTarget* target)
{
    static const Pixels pixels = loadPixels();
    if (FAILED(pixels.status)) return pixels.status;
    const auto properties = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_A8_UNORM,
        D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    return target->CreateBitmap(D2D1::SizeU(pixels.width, pixels.height), pixels.alpha.data(),
        pixels.width, properties, &m_bitmap);
}

DWRITE_TEXT_METRICS CaramelFont::measure(std::wstring_view text, float width, float height, const FontData& font)
{
    const auto layout = lines(text, std::max(width, 1.0f), font.fontSize);
    DWRITE_TEXT_METRICS metrics{};
    for (const auto& line : layout) metrics.width = std::max(metrics.width, line.width);
    metrics.widthIncludingTrailingWhitespace = metrics.width;
    metrics.height = static_cast<float>(layout.size()) * font.fontSize * 1.08f;
    metrics.left = alignedOffset(width, metrics.width, font.textAlignment);
    if (font.paragraphAlignment == DWRITE_PARAGRAPH_ALIGNMENT_CENTER) metrics.top = (height - metrics.height) * 0.5f;
    if (font.paragraphAlignment == DWRITE_PARAGRAPH_ALIGNMENT_FAR) metrics.top = height - metrics.height;
    metrics.layoutWidth = width;
    metrics.layoutHeight = height;
    metrics.lineCount = static_cast<UINT32>(layout.size());
    return metrics;
}

void CaramelFont::draw(ID2D1RenderTarget* target, ID2D1Brush* brush, std::wstring_view text,
    D2D1_RECT_F rect, const FontData& font) const
{
    const float width = rect.right - rect.left;
    const auto metrics = measure(text, width, rect.bottom - rect.top, font);
    const auto layout = lines(text, std::max(width, 1.0f), font.fontSize);
    const float scale = font.fontSize / 128.0f;
    float baseline = rect.top + metrics.top + font.fontSize * (0.891f + (1.08f - 0.999f) * 0.5f);
    const auto antialias = target->GetAntialiasMode();
    target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
    for (const auto& line : layout)
    {
        float x = rect.left + alignedOffset(width, line.width, font.textAlignment);
        for (size_t i = line.first; i < line.first + line.count; ++i)
        {
            if (text[i] == L'\r') continue;
            const auto& item = glyph(text[i]);
            const auto source = D2D1::RectF(float(item.x), float(item.y),
                float(item.x + item.width), float(item.y + item.height));
            const auto destination = D2D1::RectF(x + item.left * scale, baseline + item.top * scale,
                x + (item.left + item.width) * scale, baseline + (item.top + item.height) * scale);
            target->FillOpacityMask(m_bitmap.Get(), brush, D2D1_OPACITY_MASK_CONTENT_GRAPHICS,
                &destination, &source);
            x += item.advance * scale;
        }
        baseline += font.fontSize * 1.08f;
    }
    target->SetAntialiasMode(antialias);
}
