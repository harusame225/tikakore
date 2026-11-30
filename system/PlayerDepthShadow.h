#pragma once

#include "renderer.h"
#include <functional>

// A single shadow caster. The gameplay floor samples t4 and b8 after render().
class PlayerDepthShadow
{
public:
    bool create();
    bool render(const Vector3& light, const Vector3& feet, float height,
        const std::function<void()>& drawCaster);
    static void unbindFloor();

private:
    static constexpr UINT Resolution = 512;
    ComPtr<ID3D11DepthStencilView> m_depth;
    ComPtr<ID3D11ShaderResourceView> m_view;
    ComPtr<ID3D11Buffer> m_constants;
    ComPtr<ID3D11RasterizerState> m_raster;
};
