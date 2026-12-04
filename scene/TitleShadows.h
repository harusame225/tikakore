#pragma once

#include <array>
#include "../system/CMeshRenderer.h"
#include "../system/CShader.h"
#include "../system/DirectWrite.h"
#include "../system/PlayerDepthShadow.h"

struct TitleTextRun
{
    DirectWrite* font{};
    const char8_t* text{};
    D2D1_RECT_F rect{};
    float tilt{};
    float heightAboveFloor{};
    bool hovered{};
};

// 文字が移動、回転、画面外へ退出しても、固定枠で影のマスクを保持する。
using TitleTextRuns = std::array<TitleTextRun, 7>;

class TitleShadows
{
public:
    bool init();
    void prepareText(const TitleTextRuns& runs, float layoutScale);
    bool render(const Vector2& floorSize, const std::function<void()>& drawCasters);
    void drawText(const TitleTextRuns& runs, Vector2 screenCenter, float worldPerPixel);

    CShader floorShader;
private:
    CShader m_depthShader;
    CShader m_glyphShader;
    PlayerDepthShadow m_map;
    CMeshRenderer m_quad;
    std::array<ComPtr<ID3D11ShaderResourceView>, std::tuple_size_v<TitleTextRuns>> m_masks;
    float m_maskScale{};
};
