#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <string_view>

struct FontData;

// The game ships rendered glyph images. No font program is needed at runtime.
class CaramelFont
{
public:
    HRESULT load(ID2D1RenderTarget* target);
    void draw(ID2D1RenderTarget* target, ID2D1Brush* brush, std::wstring_view text,
        D2D1_RECT_F rect, const FontData& font) const;
    static DWRITE_TEXT_METRICS measure(std::wstring_view text, float width, float height, const FontData& font);
private:
    Microsoft::WRL::ComPtr<ID2D1Bitmap> m_bitmap;
};
