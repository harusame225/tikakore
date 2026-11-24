#pragma once

#include "CShader.h"
#include "commontypes.h"
#include <array>
#include <cstdint>

// Directional-light depth map. Slots t2/s1/b8 are reserved for shadows.
class ShadowMap
{
public:
    struct Settings
    {
        bool enabled{true};
        bool soft{true};
        float strength{0.7f};
        float softness{1.5f};
        float depthBias{0.00008f};
    };

    bool create();
    bool begin(const Vector3& minimum, const Vector3& maximum, Vector3 lightDirection);
    void endDepthPass();
    void unbind();
    void release();
    void setDepthShader();
    CShader& depthShader() { return m_depthShader; }
    void drawDebugUI();

private:
    static constexpr uint32_t RESOLUTION = 4096;
    struct Constants
    {
        Matrix4x4 lightViewProjection;
        Vector4 parameters; // inverse map size, filter radius, bias, strength
        Vector4 options;    // enabled, soft, padding
    };
    static_assert(sizeof(Constants) % 16 == 0);

    Settings m_settings;
    CShader m_depthShader;
    ComPtr<ID3D11Texture2D> m_texture;
    ComPtr<ID3D11DepthStencilView> m_depthView;
    ComPtr<ID3D11ShaderResourceView> m_resourceView;
    ComPtr<ID3D11SamplerState> m_sampler;
    ComPtr<ID3D11Buffer> m_constants;
    ComPtr<ID3D11RasterizerState> m_rasterizer;
    ComPtr<ID3D11DepthStencilState> m_depthState;
    std::array<ComPtr<ID3D11RenderTargetView>, D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> m_savedTargets;
    ComPtr<ID3D11DepthStencilView> m_savedDepth;
    ComPtr<ID3D11RasterizerState> m_savedRasterizer;
    ComPtr<ID3D11DepthStencilState> m_savedDepthState;
    ComPtr<ID3D11BlendState> m_savedBlend;
    std::array<D3D11_VIEWPORT, D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE> m_savedViewports;
    UINT m_viewportCount{};
    UINT m_stencilReference{};
    UINT m_sampleMask{};
    float m_blendFactor[4]{};
    bool m_inDepthPass{};
};
