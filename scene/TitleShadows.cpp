#include "TitleShadows.h"
#include "Stage.h"
#include "../system/CPlaneMesh.h"
#include "../system/transform.h"

bool TitleShadows::init()
{
    if (!m_depthShader.Create("shader/playerDepthVS.hlsl", "") ||
        !m_glyphShader.Create("shader/playerDepthVS.hlsl", "shader/glyphDepthPS.hlsl") ||
        !floorShader.Create("shader/domeFloorVS.hlsl", "shader/domeFloorPS.hlsl") ||
        !m_map.create()) return false;

    CPlaneMesh mesh;
    mesh.Init(1, 1, 1, 1, Color(1, 1, 1, 1), Vector3(0, 0, -1), false);
    m_quad.Init(mesh);
    return true;
}

void TitleShadows::prepareText(const TitleTextRuns& runs, float layoutScale)
{
    if (m_maskScale != layoutScale)
    {
        m_masks = {};
        m_maskScale = layoutScale;
    }
    for (std::size_t i = 0; i < runs.size(); ++i)
    {
        const auto& run = runs[i];
        if (!run.font || m_masks[i]) continue;
        const auto& r = run.rect;
        m_masks[i] = run.font->CreateGlyphMask(Renderer::GetDevice(),
            reinterpret_cast<const char*>(run.text), r.right - r.left, r.bottom - r.top);
    }
}

bool TitleShadows::render(const Vector2& floorSize, const std::function<void()>& drawCasters)
{
    return m_map.render(StageSettings::DefaultDomePosition, floorSize, [&] {
        m_depthShader.SetGPU();
        drawCasters();
    });
}

void TitleShadows::drawText(const TitleTextRuns& runs, Vector2 screenCenter, float worldPerPixel)
{
    m_glyphShader.SetGPU();
    for (std::size_t i = 0; i < runs.size(); ++i)
    {
        const auto& run = runs[i];
        if (!run.font || !m_masks[i]) continue;
        const auto& r = run.rect;
        SRT pose;
        pose.scale = {(r.right - r.left) * worldPerPixel, (r.bottom - r.top) * worldPerPixel, 1};
        pose.rot = {DirectX::XM_PIDIV2, DirectX::XMConvertToRadians(run.tilt), 0};
        pose.pos = {((r.left + r.right) * 0.5f - screenCenter.x) * worldPerPixel,
            run.heightAboveFloor, (screenCenter.y - (r.top + r.bottom) * 0.5f) * worldPerPixel};
        auto world = pose.GetMatrix();
        Renderer::SetWorldMatrix(&world);
        Renderer::GetDeviceContext()->PSSetShaderResources(0, 1, m_masks[i].GetAddressOf());
        m_quad.Draw();
    }
    ID3D11ShaderResourceView* empty = nullptr;
    Renderer::GetDeviceContext()->PSSetShaderResources(0, 1, &empty);
}
