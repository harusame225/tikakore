#pragma once

#include "renderer.h"
#include <functional>

// Shared stage actor depth map. The gameplay floor samples t4 and b8 after render().
class PlayerDepthShadow
{
public:
    bool create();
    bool render(const Vector3& light, const Vector2& floorSize,
        const std::function<void()>& drawCaster);
    static void unbindFloor();

private:
    static constexpr UINT Resolution = 2048;
    ComPtr<ID3D11DepthStencilView> m_depth;
    ComPtr<ID3D11ShaderResourceView> m_view;
    ComPtr<ID3D11Buffer> m_constants;
    ComPtr<ID3D11RasterizerState> m_raster;
    ComPtr<ID3D11SamplerState> m_comparisonSampler;
};
