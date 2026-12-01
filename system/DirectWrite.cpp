#include "DirectWrite.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <new>
#include <limits>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")

using Microsoft::WRL::ComPtr;

namespace
{
    template<class T>
    void SafeReset(ComPtr<T>& ptr)
    {
        ptr.Reset();
    }

    HRESULT HrIfNull(const void* p)
    {
        return p ? S_OK : E_POINTER;
    }

    std::wstring MultiByteToWide(UINT codePage, DWORD flags, std::string_view text)
    {
        if (text.empty()) { return {}; }

        if (text.size() > static_cast<size_t>(std::numeric_limits<int>::max()))
        {
            return {};
        }

        const int srcLen = static_cast<int>(text.size());
        const int len = MultiByteToWideChar(
            codePage,
            flags,
            text.data(),
            srcLen,
            nullptr,
            0);

        if (len <= 0) { return {}; }

        std::wstring result(static_cast<size_t>(len), L'\0');
        const int converted = MultiByteToWideChar(
            codePage,
            flags,
            text.data(),
            srcLen,
            result.data(),
            len);

        if (converted <= 0) { return {}; }
        return result;
    }

    bool FileExists(const std::wstring& path)
    {
        const DWORD attr = GetFileAttributesW(path.c_str());
        return attr != INVALID_FILE_ATTRIBUTES &&
               (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
    }
}

//=============================================================================
// CustomFontFileEnumerator
//=============================================================================
CustomFontFileEnumerator::CustomFontFileEnumerator(
    IDWriteFactory* factory,
    std::vector<std::wstring> fontFilePaths)
    : m_factory(factory)
    , m_fontFilePaths(std::move(fontFilePaths))
{
}

HRESULT CustomFontFileEnumerator::QueryInterface(REFIID iid, void** ppvObject)
{
    if (!ppvObject) { return E_POINTER; }

    if (iid == __uuidof(IUnknown) || iid == __uuidof(IDWriteFontFileEnumerator))
    {
        *ppvObject = static_cast<IDWriteFontFileEnumerator*>(this);
        AddRef();
        return S_OK;
    }

    *ppvObject = nullptr;
    return E_NOINTERFACE;
}

ULONG CustomFontFileEnumerator::AddRef()
{
    return static_cast<ULONG>(InterlockedIncrement(&m_refCount));
}

ULONG CustomFontFileEnumerator::Release()
{
    const ULONG count = static_cast<ULONG>(InterlockedDecrement(&m_refCount));
    if (count == 0) { delete this; }
    return count;
}

HRESULT CustomFontFileEnumerator::MoveNext(BOOL* hasCurrentFile) noexcept
{
    if (!hasCurrentFile) { return E_POINTER; }

    ++m_currentFileIndex;
    *hasCurrentFile =
        (m_currentFileIndex >= 0 &&
         m_currentFileIndex < static_cast<int>(m_fontFilePaths.size()))
        ? TRUE
        : FALSE;

    return S_OK;
}

HRESULT CustomFontFileEnumerator::GetCurrentFontFile(IDWriteFontFile** fontFile) noexcept
{
    if (!fontFile) { return E_POINTER; }
    *fontFile = nullptr;

    if (!m_factory) { return E_FAIL; }
    if (m_currentFileIndex < 0 ||
        m_currentFileIndex >= static_cast<int>(m_fontFilePaths.size()))
    {
        return E_FAIL;
    }

    return m_factory->CreateFontFileReference(
        m_fontFilePaths[static_cast<size_t>(m_currentFileIndex)].c_str(),
        nullptr,
        fontFile);
}

//=============================================================================
// CustomFontCollectionLoader
//=============================================================================
HRESULT CustomFontCollectionLoader::QueryInterface(REFIID iid, void** ppvObject)
{
    if (!ppvObject) { return E_POINTER; }

    if (iid == __uuidof(IUnknown) || iid == __uuidof(IDWriteFontCollectionLoader))
    {
        *ppvObject = static_cast<IDWriteFontCollectionLoader*>(this);
        AddRef();
        return S_OK;
    }

    *ppvObject = nullptr;
    return E_NOINTERFACE;
}

ULONG CustomFontCollectionLoader::AddRef()
{
    return static_cast<ULONG>(InterlockedIncrement(&m_refCount));
}

ULONG CustomFontCollectionLoader::Release()
{
    const ULONG count = static_cast<ULONG>(InterlockedDecrement(&m_refCount));
    if (count == 0) { delete this; }
    return count;
}

HRESULT CustomFontCollectionLoader::CreateEnumeratorFromKey(
    IDWriteFactory* factory,
    void const* /*collectionKey*/,
    UINT32 /*collectionKeySize*/,
    IDWriteFontFileEnumerator** fontFileEnumerator) noexcept
{
    if (!factory || !fontFileEnumerator) { return E_POINTER; }
    *fontFileEnumerator = nullptr;

    auto* enumerator = new (std::nothrow) CustomFontFileEnumerator(
        factory,
        m_fontFilePaths);

    if (!enumerator) { return E_OUTOFMEMORY; }

    *fontFileEnumerator = enumerator;
    return S_OK;
}

//=============================================================================
// DirectWrite
//=============================================================================
DirectWrite::~DirectWrite()
{
    Shutdown();
}

void DirectWrite::Shutdown()
{
    if (m_loaderRegistered && m_dwriteFactory && m_fontCollectionLoader)
    {
        m_dwriteFactory->UnregisterFontCollectionLoader(m_fontCollectionLoader.Get());
    }

    m_loaderRegistered = false;

    m_fontFiles.clear();
    m_fontNames.clear();
    m_currentText.clear();
    m_totalTime = 0.0f;

    fontCollection.Reset();
    m_textLayout.Reset();
    m_textFormat.Reset();
    m_textBrush.Reset();
    m_shadowBrush.Reset();
    m_fontCollectionLoader.Reset();
    m_dwriteFactory.Reset();
    m_caramelFont = {};
    m_caramelReady = false;
    m_renderTarget.Reset();
    m_backBuffer.Reset();
    m_d2dFactory.Reset();
}

HRESULT DirectWrite::Init(IDXGISwapChain* swapChain)
{
    if (!swapChain) { return E_POINTER; }

    Shutdown();

    HRESULT hr = swapChain->GetBuffer(0, IID_PPV_ARGS(m_backBuffer.GetAddressOf()));
    if (FAILED(hr)) { return hr; }

    hr = D2D1CreateFactory(
        D2D1_FACTORY_TYPE_SINGLE_THREADED,
        m_d2dFactory.GetAddressOf());
    if (FAILED(hr)) { return hr; }

    const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_PREMULTIPLIED));

    hr = m_d2dFactory->CreateDxgiSurfaceRenderTarget(
        m_backBuffer.Get(),
        &props,
        m_renderTarget.GetAddressOf());
    if (FAILED(hr)) { return hr; }

    m_renderTarget->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);

    hr = DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED,
        __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(m_dwriteFactory.GetAddressOf()));
    if (FAILED(hr)) { return hr; }

    m_fontCollectionLoader.Attach(new (std::nothrow) CustomFontCollectionLoader());
    if (!m_fontCollectionLoader) { return E_OUTOFMEMORY; }

    hr = m_dwriteFactory->RegisterFontCollectionLoader(m_fontCollectionLoader.Get());
    if (FAILED(hr)) { return hr; }
    m_loaderRegistered = true;

    hr = FontLoader();
    if (FAILED(hr)) { return hr; }

    return CreateTextFormat();
}

void DirectWrite::SetFont(FontData setting)
{
    m_setting = std::move(setting);

    const HRESULT hr = CreateTextFormat();
    assert(SUCCEEDED(hr) && "DirectWrite::SetFont failed.");
}

void DirectWrite::SetFonts(
    FontList::FontName fontName,
    DWRITE_FONT_WEIGHT fontWeight,
    DWRITE_FONT_STYLE fontStyle,
    DWRITE_FONT_STRETCH fontStretch,
    FLOAT fontSize,
    std::wstring localeName,
    DWRITE_TEXT_ALIGNMENT textAlignment,
    D2D1_COLOR_F color,
    D2D1_COLOR_F shadowColor,
    D2D1_POINT_2F shadowOffset)
{
    FontData setting;
    setting.font = fontName;
    setting.fontWeight = fontWeight;
    setting.fontStyle = fontStyle;
    setting.fontStretch = fontStretch;
    setting.fontSize = fontSize;
    setting.localeName = std::move(localeName);
    setting.textAlignment = textAlignment;
    setting.Color = color;
    setting.shadowColor = shadowColor;
    setting.shadowOffset = shadowOffset;

    SetFont(setting);
}

HRESULT DirectWrite::CreateTextFormat()
{
    if (!m_dwriteFactory || !m_renderTarget) { return E_FAIL; }

    m_textFormat.Reset();
    m_textLayout.Reset();
    m_currentText.clear();

    if (m_setting.font == FontList::FontName::CaramelHop && !m_caramelReady)
    {
        const HRESULT status = m_caramelFont.load(m_renderTarget.Get());
        if (FAILED(status)) return status;
        m_caramelReady = true;
    }
    std::wstring familyName = ResolveFontFamilyName(m_setting.font);
    IDWriteFontCollection* collection = fontCollection.Get();

    if (familyName.empty())
    {
        familyName = L"Yu Gothic UI";
        collection = nullptr;
    }

    HRESULT hr = m_dwriteFactory->CreateTextFormat(
        familyName.c_str(),
        collection,
        m_setting.fontWeight,
        m_setting.fontStyle,
        m_setting.fontStretch,
        m_setting.fontSize,
        m_setting.localeName.c_str(),
        m_textFormat.GetAddressOf());
    if (FAILED(hr))
    {
        // Fallback to a system font.
        hr = m_dwriteFactory->CreateTextFormat(
            L"Yu Gothic UI",
            nullptr,
            m_setting.fontWeight,
            m_setting.fontStyle,
            m_setting.fontStretch,
            m_setting.fontSize,
            m_setting.localeName.c_str(),
            m_textFormat.GetAddressOf());
        if (FAILED(hr)) { return hr; }
    }

    hr = m_textFormat->SetTextAlignment(m_setting.textAlignment);
    if (FAILED(hr)) { return hr; }

    hr = m_textFormat->SetParagraphAlignment(m_setting.paragraphAlignment);
    if (FAILED(hr)) { return hr; }

    return CreateBrushes();
}

HRESULT DirectWrite::CreateBrushes()
{
    if (!m_renderTarget) { return E_FAIL; }

    m_textBrush.Reset();
    m_shadowBrush.Reset();

    HRESULT hr = m_renderTarget->CreateSolidColorBrush(
        m_setting.Color,
        m_textBrush.GetAddressOf());
    if (FAILED(hr)) { return hr; }

    return m_renderTarget->CreateSolidColorBrush(
        m_setting.shadowColor,
        m_shadowBrush.GetAddressOf());
}

HRESULT DirectWrite::DrawString(
    const std::wstring& text,
    DirectX::SimpleMath::Vector2 pos,
    D2D1_DRAW_TEXT_OPTIONS options,
    bool shadow)
{
    if (!m_renderTarget || !m_dwriteFactory || !m_textFormat) { return E_FAIL; }

    const std::wstring normalized = NormalizeText(text);

    HRESULT hr = CreateTextLayoutIfNeeded(normalized);
    if (FAILED(hr)) { return hr; }

    return DrawCurrentTextLayout(
        D2D1::Point2F(pos.x, pos.y),
        options,
        shadow);
}

HRESULT DirectWrite::DrawString(
    const std::string& textUtf8,
    D2D1_RECT_F rect,
    D2D1_DRAW_TEXT_OPTIONS options,
    bool shadow,
    float rotationDegrees)
{
    if (!m_renderTarget || !m_textFormat || !m_textBrush) { return E_FAIL; }

    const std::wstring text = NormalizeText(Utf8OrAcpToWide(textUtf8));

    m_renderTarget->BeginDraw();

    D2D1::Matrix3x2F previousTransform;
    if (rotationDegrees != 0.0f)
    {
        m_renderTarget->GetTransform(&previousTransform);
        const auto center = D2D1::Point2F((rect.left + rect.right) * 0.5f, (rect.top + rect.bottom) * 0.5f);
        m_renderTarget->SetTransform(D2D1::Matrix3x2F::Rotation(rotationDegrees, center) * previousTransform);
    }

    if (shadow && m_shadowBrush)
    {
        const D2D1_RECT_F shadowRect = D2D1::RectF(
            rect.left + m_setting.shadowOffset.x,
            rect.top + m_setting.shadowOffset.y,
            rect.right + m_setting.shadowOffset.x,
            rect.bottom + m_setting.shadowOffset.y);

        DrawTextOnTarget(m_renderTarget.Get(), text, shadowRect, m_shadowBrush.Get(), options);
    }

    DrawTextOnTarget(m_renderTarget.Get(), text, rect, m_textBrush.Get(), options);

    if (rotationDegrees != 0.0f)
        m_renderTarget->SetTransform(previousTransform);

    return m_renderTarget->EndDraw();
}

HRESULT DirectWrite::DrawTextOnTarget(ID2D1RenderTarget* target, const std::wstring& text,
    D2D1_RECT_F rect, ID2D1SolidColorBrush* brush, D2D1_DRAW_TEXT_OPTIONS options) const
{
    if (m_setting.font != FontList::FontName::CaramelHop)
    {
        target->DrawText(text.c_str(), static_cast<UINT32>(text.size()), m_textFormat.Get(), rect, brush, options);
        return S_OK;
    }
    if (target == m_renderTarget.Get())
    {
        m_caramelFont.draw(target, brush, text, rect, m_setting);
        return S_OK;
    }
    // Glyph shadow masks have their own Direct2D resource domain.
    CaramelFont maskFont;
    const HRESULT status = maskFont.load(target);
    if (SUCCEEDED(status)) maskFont.draw(target, brush, text, rect, m_setting);
    return status;
}

ComPtr<ID3D11ShaderResourceView> DirectWrite::CreateGlyphMask(
    ID3D11Device* device, std::string_view text, float width, float height) const
{
    if (!device || !m_d2dFactory || !m_textFormat || width <= 0 || height <= 0) return {};
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(std::ceil(width));
    desc.Height = static_cast<UINT>(std::ceil(height));
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<IDXGISurface> surface;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &texture)) ||
        FAILED(texture.As(&surface))) return {};

    ComPtr<ID2D1RenderTarget> target;
    const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(desc.Format, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    if (FAILED(m_d2dFactory->CreateDxgiSurfaceRenderTarget(surface.Get(), &props, &target))) return {};
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), &brush))) return {};
    const auto glyphs = NormalizeText(Utf8OrAcpToWide(text));
    target->BeginDraw();
    target->Clear(D2D1::ColorF(0, 0, 0, 0));
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    target->SetTransform(D2D1::Matrix3x2F::Scale(desc.Width / width, desc.Height / height));
    const HRESULT drawStatus = DrawTextOnTarget(target.Get(), glyphs, D2D1::RectF(0, 0, width, height),
        brush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
    const HRESULT endStatus = target->EndDraw();
    if (FAILED(drawStatus) || FAILED(endStatus)) return {};
    ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &view))) return {};
    return view;
}

HRESULT DirectWrite::DrawHealthCircle(D2D1_POINT_2F center, float radius, float ratio)
{
    if (!m_renderTarget || !m_d2dFactory || !m_textBrush || radius <= 0) return E_FAIL;
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    ComPtr<ID2D1PathGeometry> wedge;
    if (ratio > 0.0f && ratio < 1.0f)
    {
        HRESULT hr = m_d2dFactory->CreatePathGeometry(wedge.GetAddressOf());
        if (FAILED(hr)) return hr;
        ComPtr<ID2D1GeometrySink> sink;
        hr = wedge->Open(sink.GetAddressOf());
        if (FAILED(hr)) return hr;
        const float angle = ratio * 6.28318530718f;
        sink->BeginFigure(center, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine(D2D1::Point2F(center.x, center.y - radius));
        sink->AddArc(D2D1::ArcSegment(
            D2D1::Point2F(center.x + std::sin(angle) * radius, center.y - std::cos(angle) * radius),
            D2D1::SizeF(radius, radius), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE,
            ratio > 0.5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        hr = sink->Close();
        if (FAILED(hr)) return hr;
    }
    const auto previousColor = m_textBrush->GetColor();
    const float previousOpacity = m_textBrush->GetOpacity();
    const auto circle = D2D1::Ellipse(center, radius, radius);
    m_renderTarget->BeginDraw();
    m_textBrush->SetOpacity(1.0f);
    m_textBrush->SetColor(D2D1::ColorF(0.08f, 0.08f, 0.08f));
    m_renderTarget->FillEllipse(circle, m_textBrush.Get());
    m_textBrush->SetColor(D2D1::ColorF(0.12f, 0.70f, 0.29f));
    if (ratio >= 1.0f) m_renderTarget->FillEllipse(circle, m_textBrush.Get());
    else if (wedge) m_renderTarget->FillGeometry(wedge.Get(), m_textBrush.Get());
    m_textBrush->SetColor(D2D1::ColorF(D2D1::ColorF::White));
    m_renderTarget->DrawEllipse(circle, m_textBrush.Get(), 4.0f);
    const HRESULT result = m_renderTarget->EndDraw();
    m_textBrush->SetColor(previousColor);
    m_textBrush->SetOpacity(previousOpacity);
    return result;
}

HRESULT DirectWrite::MeasureString(const std::string& textUtf8, float width, float height,
    DWRITE_TEXT_METRICS& metrics)
{
    if (!m_dwriteFactory || !m_textFormat) return E_FAIL;
    const std::wstring text = NormalizeText(Utf8OrAcpToWide(textUtf8));
    ComPtr<IDWriteTextLayout> layout;
    const HRESULT hr = m_dwriteFactory->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()),
        m_textFormat.Get(), std::max(width, 1.0f), std::max(height, 1.0f), layout.GetAddressOf());
    return FAILED(hr) ? hr : layout->GetMetrics(&metrics);
}

HRESULT DirectWrite::DrawStringFaded(const std::string& textUtf8, D2D1_RECT_F rect, float opacity)
{
    if (!m_textBrush || !m_shadowBrush) return E_FAIL;
    const float previousTextOpacity = m_textBrush->GetOpacity();
    const float previousShadowOpacity = m_shadowBrush->GetOpacity();
    const float alpha = std::clamp(opacity, 0.0f, 1.0f);
    m_textBrush->SetOpacity(previousTextOpacity * alpha);
    m_shadowBrush->SetOpacity(previousShadowOpacity * alpha);
    const HRESULT hr = DrawString(textUtf8, rect, D2D1_DRAW_TEXT_OPTIONS_NONE, true);
    m_textBrush->SetOpacity(previousTextOpacity);
    m_shadowBrush->SetOpacity(previousShadowOpacity);
    return hr;
}

HRESULT DirectWrite::DrawFadedOverlay(const std::string& textUtf8,
    D2D1_RECT_F rect, float textOpacity, float backgroundOpacity)
{
    if (!m_renderTarget || !m_textFormat || !m_textBrush || !m_shadowBrush) return E_FAIL;
    const std::wstring text = NormalizeText(Utf8OrAcpToWide(textUtf8));
    const auto previousColor = m_shadowBrush->GetColor();
    const float previousShadowOpacity = m_shadowBrush->GetOpacity();
    const float previousTextOpacity = m_textBrush->GetOpacity();
    m_renderTarget->BeginDraw();
    m_shadowBrush->SetColor(D2D1::ColorF(D2D1::ColorF::Black));
    m_shadowBrush->SetOpacity(std::clamp(backgroundOpacity, 0.0f, 1.0f));
    m_renderTarget->FillRectangle(rect, m_shadowBrush.Get());
    m_textBrush->SetOpacity(std::clamp(textOpacity, 0.0f, 1.0f));
    m_renderTarget->DrawText(text.c_str(), static_cast<UINT32>(text.size()),
        m_textFormat.Get(), rect, m_textBrush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
    const HRESULT result = m_renderTarget->EndDraw();
    m_shadowBrush->SetColor(previousColor);
    m_shadowBrush->SetOpacity(previousShadowOpacity);
    m_textBrush->SetOpacity(previousTextOpacity);
    return result;
}

HRESULT DirectWrite::CreateTextLayoutIfNeeded(const std::wstring& text)
{
    if (!m_dwriteFactory || !m_textFormat || !m_renderTarget) { return E_FAIL; }

    if (m_textLayout && m_currentText == text) { return S_OK; }

    m_currentText = text;
    m_textLayout.Reset();

    const D2D1_SIZE_F targetSize = m_renderTarget->GetSize();

    return m_dwriteFactory->CreateTextLayout(
        text.c_str(),
        static_cast<UINT32>(text.size()),
        m_textFormat.Get(),
        targetSize.width,
        targetSize.height,
        m_textLayout.GetAddressOf());
}

HRESULT DirectWrite::DrawCurrentTextLayout(
    D2D1_POINT_2F pos,
    D2D1_DRAW_TEXT_OPTIONS options,
    bool shadow)
{
    if (!m_renderTarget || !m_textLayout || !m_textBrush) { return E_FAIL; }

    m_renderTarget->BeginDraw();

    if (shadow && m_shadowBrush)
    {
        m_renderTarget->DrawTextLayout(
            D2D1::Point2F(
                pos.x + m_setting.shadowOffset.x,
                pos.y + m_setting.shadowOffset.y),
            m_textLayout.Get(),
            m_shadowBrush.Get(),
            options);
    }

    m_renderTarget->DrawTextLayout(
        pos,
        m_textLayout.Get(),
        m_textBrush.Get(),
        options);

    return m_renderTarget->EndDraw();
}

HRESULT DirectWrite::DrawStringPartial(
    const std::wstring& text,
    DirectX::SimpleMath::Vector2 pos,
    bool shadow,
    const std::vector<PartialStyle>& styles,
    float delayTime,
    float elapsedTime,
    D2D1_DRAW_TEXT_OPTIONS options)
{
    if (!m_renderTarget || !m_dwriteFactory || !m_textFormat) { return E_FAIL; }

    const std::wstring normalized = NormalizeText(text);

    m_totalTime += elapsedTime;

    size_t displayCount = normalized.size();
    if (delayTime > 0.0f)
    {
        displayCount = static_cast<size_t>(m_totalTime / delayTime);
        displayCount = std::min(displayCount, normalized.size());
    }

    const std::wstring partialText = normalized.substr(0, displayCount);

    const bool needsNewLayout =
        !m_textLayout ||
        m_currentText != partialText ||
        !styles.empty(); // Style brushes are layout drawing effects, so rebuild when styles are supplied.

    if (needsNewLayout)
    {
        m_currentText = partialText;
        m_textLayout.Reset();

        const D2D1_SIZE_F targetSize = m_renderTarget->GetSize();
        HRESULT hr = m_dwriteFactory->CreateTextLayout(
            partialText.c_str(),
            static_cast<UINT32>(partialText.size()),
            m_textFormat.Get(),
            targetSize.width,
            targetSize.height,
            m_textLayout.GetAddressOf());
        if (FAILED(hr)) { return hr; }

        const UINT32 totalLen = static_cast<UINT32>(partialText.size());
        for (const PartialStyle& style : styles)
        {
            if (style.start >= totalLen || style.length == 0) { continue; }

            const UINT32 length = std::min<UINT32>(
                style.length,
                totalLen - style.start);

            const DWRITE_TEXT_RANGE range = { style.start, length };

            if (style.useFont)
            {
                const std::wstring familyName = ResolveFontFamilyName(style.font);
                if (!familyName.empty())
                {
                    hr = m_textLayout->SetFontFamilyName(familyName.c_str(), range);
                    if (FAILED(hr)) { return hr; }
                }
            }

            if (style.useColor)
            {
                ComPtr<ID2D1SolidColorBrush> brush;
                hr = m_renderTarget->CreateSolidColorBrush(style.color, brush.GetAddressOf());
                if (FAILED(hr)) { return hr; }

                hr = m_textLayout->SetDrawingEffect(brush.Get(), range);
                if (FAILED(hr)) { return hr; }
            }
        }
    }

    return DrawCurrentTextLayout(
        D2D1::Point2F(pos.x, pos.y),
        options,
        shadow);
}

HRESULT DirectWrite::FontLoader()
{
    return RebuildFontCollection();
}

HRESULT DirectWrite::RebuildFontCollection()
{
    if (!m_dwriteFactory || !m_fontCollectionLoader) { return E_FAIL; }

    const std::vector<std::wstring> paths = FontList::RebuildAllFontPaths();

    HRESULT hr = LoadFontFiles(paths);
    if (FAILED(hr)) { return hr; }

    m_fontCollectionLoader->SetFontFilePaths(paths);
    fontCollection.Reset();

    hr = m_dwriteFactory->CreateCustomFontCollection(
        m_fontCollectionLoader.Get(),
        &m_collectionKey,
        sizeof(m_collectionKey),
        fontCollection.GetAddressOf());
    if (FAILED(hr)) { return hr; }

    hr = RefreshFontNames(fontCollection.Get(), L"ja-jp", false);
    if (FAILED(hr)) { return hr; }

    ResetText();
    return S_OK;
}

HRESULT DirectWrite::LoadFontFiles(const std::vector<std::wstring>& fontPaths)
{
    if (!m_dwriteFactory) { return E_FAIL; }

    m_fontFiles.clear();
    m_fontFiles.reserve(fontPaths.size());

    for (const auto& path : fontPaths)
    {
        if (!FileExists(path))
        {
            std::fwprintf(stderr, L"Font file not found: %s\n", path.c_str());
            return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
        }

        ComPtr<IDWriteFontFile> fontFile;
        HRESULT hr = m_dwriteFactory->CreateFontFileReference(
            path.c_str(),
            nullptr,
            fontFile.GetAddressOf());
        if (FAILED(hr))
        {
            std::fwprintf(stderr, L"Failed to load font file: %s\n", path.c_str());
            return hr;
        }

        m_fontFiles.emplace_back(fontFile);
    }

    return S_OK;
}

std::wstring DirectWrite::GetFontName(int index) const
{
    if (m_fontNames.empty()) { return {}; }

    if (index < 0 || index >= static_cast<int>(m_fontNames.size()))
    {
        return m_fontNames.front();
    }

    return m_fontNames[static_cast<size_t>(index)];
}

int DirectWrite::GetFontNameNum() const
{
    return static_cast<int>(m_fontNames.size());
}

HRESULT DirectWrite::GetFontFamilyName(
    IDWriteFontCollection* customFontCollection,
    std::wstring locale)
{
    return RefreshFontNames(customFontCollection, locale, false);
}

HRESULT DirectWrite::GetAllFontFamilyName(IDWriteFontCollection* customFontCollection)
{
    return RefreshFontNames(customFontCollection, L"ja-jp", true);
}

HRESULT DirectWrite::RefreshFontNames(
    IDWriteFontCollection* collection,
    const std::wstring& locale,
    bool allLocalizedNames)
{
    if (!collection) { return E_POINTER; }

    m_fontNames.clear();

    const UINT32 familyCount = collection->GetFontFamilyCount();
    for (UINT32 i = 0; i < familyCount; ++i)
    {
        ComPtr<IDWriteFontFamily> fontFamily;
        HRESULT hr = collection->GetFontFamily(i, fontFamily.GetAddressOf());
        if (FAILED(hr)) { return hr; }

        ComPtr<IDWriteLocalizedStrings> familyNames;
        hr = fontFamily->GetFamilyNames(familyNames.GetAddressOf());
        if (FAILED(hr)) { return hr; }

        if (allLocalizedNames)
        {
            const UINT32 nameCount = familyNames->GetCount();
            for (UINT32 j = 0; j < nameCount; ++j)
            {
                UINT32 length = 0;
                hr = familyNames->GetStringLength(j, &length);
                if (FAILED(hr)) { return hr; }

                std::wstring name(length + 1, L'\0');
                hr = familyNames->GetString(j, name.data(), length + 1);
                if (FAILED(hr)) { return hr; }

                if (!name.empty() && name.back() == L'\0') { name.pop_back(); }
                if (std::find(m_fontNames.begin(), m_fontNames.end(), name) == m_fontNames.end())
                {
                    m_fontNames.emplace_back(std::move(name));
                }
            }
        }
        else
        {
            UINT32 index = 0;
            BOOL exists = FALSE;

            hr = familyNames->FindLocaleName(locale.c_str(), &index, &exists);
            if (FAILED(hr)) { return hr; }

            if (!exists)
            {
                hr = familyNames->FindLocaleName(L"ja-jp", &index, &exists);
                if (FAILED(hr)) { return hr; }
            }

            if (!exists)
            {
                hr = familyNames->FindLocaleName(L"en-us", &index, &exists);
                if (FAILED(hr)) { return hr; }
            }

            if (!exists) { index = 0; }

            UINT32 length = 0;
            hr = familyNames->GetStringLength(index, &length);
            if (FAILED(hr)) { return hr; }

            std::wstring name(length + 1, L'\0');
            hr = familyNames->GetString(index, name.data(), length + 1);
            if (FAILED(hr)) { return hr; }

            if (!name.empty() && name.back() == L'\0') { name.pop_back(); }
            if (std::find(m_fontNames.begin(), m_fontNames.end(), name) == m_fontNames.end())
            {
                m_fontNames.emplace_back(std::move(name));
            }
        }
    }

    return m_fontNames.empty() ? S_FALSE : S_OK;
}

void DirectWrite::ResetText()
{
    m_textLayout.Reset();
    m_currentText.clear();
    m_totalTime = 0.0f;
}

HRESULT DirectWrite::ChangeTextFont(
    IDWriteTextLayout* textLayout,
    FontList::FontName fontName,
    UINT32 startChar,
    UINT32 length)
{
    if (!textLayout) { return E_POINTER; }

    const std::wstring familyName = ResolveFontFamilyName(fontName);
    if (familyName.empty()) { return E_FAIL; }

    const DWRITE_TEXT_RANGE range = { startChar, length };
    return textLayout->SetFontFamilyName(familyName.c_str(), range);
}

int DirectWrite::AddFont(const std::wstring& fontPath)
{
    if (!FileExists(fontPath)) { return -1; }

    const auto& defaults = FontList::GetDefaultFontPaths();
    for (size_t i = 0; i < defaults.size(); ++i)
    {
        if (defaults[i] == fontPath) { return static_cast<int>(i); }
    }

    auto& runtime = FontList::GetRuntimeFontPaths();
    for (size_t i = 0; i < runtime.size(); ++i)
    {
        if (runtime[i] == fontPath)
        {
            return static_cast<int>(defaults.size() + i);
        }
    }

    runtime.emplace_back(fontPath);
    FontList::RebuildAllFontPaths();

    HRESULT hr = RebuildFontCollection();
    if (FAILED(hr))
    {
        runtime.pop_back();
        FontList::RebuildAllFontPaths();
        RebuildFontCollection();
        return -1;
    }

    return static_cast<int>(m_fontNames.size()) - 1;
}

void DirectWrite::SetFontByName(const std::wstring& familyName, FontData setting)
{
    m_setting = std::move(setting);

    if (!m_dwriteFactory || !m_renderTarget) { return; }

    m_textFormat.Reset();
    m_textLayout.Reset();
    m_currentText.clear();

    HRESULT hr = m_dwriteFactory->CreateTextFormat(
        familyName.c_str(),
        fontCollection.Get(),
        m_setting.fontWeight,
        m_setting.fontStyle,
        m_setting.fontStretch,
        m_setting.fontSize,
        m_setting.localeName.c_str(),
        m_textFormat.GetAddressOf());

    if (FAILED(hr))
    {
        hr = m_dwriteFactory->CreateTextFormat(
            familyName.c_str(),
            nullptr,
            m_setting.fontWeight,
            m_setting.fontStyle,
            m_setting.fontStretch,
            m_setting.fontSize,
            m_setting.localeName.c_str(),
            m_textFormat.GetAddressOf());
    }

    assert(SUCCEEDED(hr) && "DirectWrite::SetFontByName failed.");
    if (FAILED(hr)) { return; }

    m_textFormat->SetTextAlignment(m_setting.textAlignment);
    m_textFormat->SetParagraphAlignment(m_setting.paragraphAlignment);
    CreateBrushes();
}

std::wstring DirectWrite::NormalizeText(std::wstring text) const
{
    for (wchar_t& ch : text)
    {
        if (ch == m_lineBreakMarker)
        {
            ch = L'\n';
        }
    }
    return text;
}

std::wstring DirectWrite::ResolveFontFamilyName(FontList::FontName fontName) const
{
    const int index = static_cast<int>(fontName);
    if (index >= 0 && index < static_cast<int>(m_fontNames.size()))
    {
        return m_fontNames[static_cast<size_t>(index)];
    }

    if (!m_fontNames.empty())
    {
        return m_fontNames.front();
    }

    return L"Yu Gothic UI";
}

std::wstring DirectWrite::Utf8OrAcpToWide(std::string_view text) const
{
    std::wstring result = MultiByteToWide(CP_UTF8, MB_ERR_INVALID_CHARS, text);
    if (!result.empty() || text.empty())
    {
        return result;
    }

    return MultiByteToWide(CP_ACP, 0, text);
}
