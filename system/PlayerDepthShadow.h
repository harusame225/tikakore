#pragma once

#include "renderer.h"
#include <functional>

// Shared stage actor depth map. The gameplay floor samples t4 and b8 after render().
class PlayerDepthShadow
{
public:
    bool create(UINT resolution = 2048);
    bool render(const Vector3& light, const Vector2& floorSize,
        const std::function<void()>& drawCaster);
    bool renderSpot(const Vector3& target, float radius, float intensity,
        const std::function<void()>& drawCaster);
    static void unbindFloor();
    static void unbindSpot();

private:
    bool renderArea(const Vector3& light, const Vector3& target, const Vector2& halfSize,
        float intensity, bool spot, const std::function<void()>& drawCaster);
    UINT m_resolution{};
    ComPtr<ID3D11DepthStencilView> m_depth;
    ComPtr<ID3D11ShaderResourceView> m_view;
    ComPtr<ID3D11Buffer> m_constants;
    ComPtr<ID3D11RasterizerState> m_raster;
    ComPtr<ID3D11SamplerState> m_comparisonSampler;
};
