#include "PlayerDepthShadow.h"

#include <algorithm>

namespace
{
    struct ShadowConstants
    {
        DirectX::XMFLOAT4X4 lightViewProjection;
        DirectX::XMFLOAT4 lightPosition;
        DirectX::XMFLOAT4 strength;
    };
}

bool PlayerDepthShadow::create(UINT resolution)
{
    auto* device = Renderer::GetDevice();
    D3D11_TEXTURE2D_DESC texture{};
    m_resolution = texture.Width = texture.Height = resolution;
    texture.ArraySize = texture.MipLevels = texture.SampleDesc.Count = 1;
    texture.Format = DXGI_FORMAT_R32_TYPELESS;
    texture.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> map;
    if (FAILED(device->CreateTexture2D(&texture, nullptr, &map))) return false;

    D3D11_DEPTH_STENCIL_VIEW_DESC depth{};
    depth.Format = DXGI_FORMAT_D32_FLOAT;
    depth.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    if (FAILED(device->CreateDepthStencilView(map.Get(), &depth, &m_depth))) return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_R32_FLOAT;
    view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    view.Texture2D.MipLevels = 1;
    if (FAILED(device->CreateShaderResourceView(map.Get(), &view, &m_view))) return false;

    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof(ShadowConstants);
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(device->CreateBuffer(&buffer, nullptr, &m_constants))) return false;
    // Hardware comparison filtering interpolates visibility across depth texels.
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
    sampler.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    std::fill_n(sampler.BorderColor, 4, 1.0f);
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device->CreateSamplerState(&sampler, &m_comparisonSampler))) return false;

    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    return SUCCEEDED(device->CreateRasterizerState(&raster, &m_raster));
}

bool PlayerDepthShadow::render(const Vector3& light, const Vector2& floorSize,
    const std::function<void()>& drawCaster)
{
    if (floorSize.x <= 0 || floorSize.y <= 0) return false;
    return renderArea(light, {0, 0, 0}, {floorSize.x * 0.5f + 4, floorSize.y * 0.5f + 4},
        1.0f, false, drawCaster);
}

bool PlayerDepthShadow::renderSpot(const Vector3& target, float radius, float intensity,
    const std::function<void()>& drawCaster)
{
    if (intensity <= 0 || radius <= 0) return false;
    // Offset the lamp so the silhouette is visible beside the player's feet.
    const Vector3 light = target + Vector3(-36, 100, -30);
    return renderArea(light, target, {radius, radius}, intensity, true, drawCaster);
}

bool PlayerDepthShadow::renderArea(const Vector3& light, const Vector3& target,
    const Vector2& halfSize, float intensity, bool spot, const std::function<void()>& drawCaster)
{
    using namespace DirectX;
    const float height = light.y - target.y;
    if (height <= 0) return false;
    const float nearZ = std::max(0.1f, height * 0.005f);
    const float farZ = std::max(light.y, height) + 100.0f;
    const float scale = nearZ / height;
    const XMMATRIX view = XMMatrixLookToLH(light, XMVectorSet(0, -1, 0, 0), XMVectorSet(0, 0, 1, 0));
    const XMMATRIX projection = XMMatrixPerspectiveOffCenterLH(
        (target.x - light.x - halfSize.x) * scale, (target.x - light.x + halfSize.x) * scale,
        (target.z - light.z - halfSize.y) * scale, (target.z - light.z + halfSize.y) * scale, nearZ, farZ);
    ShadowConstants constants{};
    XMStoreFloat4x4(&constants.lightViewProjection, XMMatrixTranspose(view * projection));
    // Convert a small world-height bias into projected depth in the receiver shader.
    const float biasFactor = 0.08f * nearZ * farZ / (farZ - nearZ);
    constants.lightPosition = XMFLOAT4(light.x, light.y, light.z, biasFactor);

    constants.strength.x = intensity;
    auto* gpu = Renderer::GetDeviceContext();
    gpu->UpdateSubresource(m_constants.Get(), 0, nullptr, &constants, 0, 0);
    // Renderer and the scene camera use a single color target and viewport.
    ComPtr<ID3D11RenderTargetView> color;
    ComPtr<ID3D11DepthStencilView> depth;
    ComPtr<ID3D11DepthStencilState> depthState;
    ComPtr<ID3D11RasterizerState> raster;
    UINT stencilRef{}, viewportCount = 1;
    D3D11_VIEWPORT viewport{};
    gpu->OMGetRenderTargets(1, &color, &depth);
    gpu->OMGetDepthStencilState(&depthState, &stencilRef);
    gpu->RSGetState(&raster);
    gpu->RSGetViewports(&viewportCount, &viewport);

    if (spot) unbindSpot();
    else unbindFloor();
    gpu->OMSetRenderTargets(0, nullptr, m_depth.Get());
    gpu->ClearDepthStencilView(m_depth.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    gpu->OMSetDepthStencilState(nullptr, 0); // LESS, depth writes enabled.
    gpu->RSSetState(m_raster.Get());
    const D3D11_VIEWPORT mapViewport{0, 0, float(m_resolution), float(m_resolution), 0, 1};
    gpu->RSSetViewports(1, &mapViewport);
    gpu->VSSetConstantBuffers(8, 1, m_constants.GetAddressOf());
    drawCaster();

    gpu->OMSetRenderTargets(1, color.GetAddressOf(), depth.Get());
    gpu->OMSetDepthStencilState(depthState.Get(), stencilRef);
    gpu->RSSetState(raster.Get());
    gpu->RSSetViewports(viewportCount, &viewport);
    ID3D11Buffer* empty = nullptr;
    gpu->VSSetConstantBuffers(8, 1, &empty);
    gpu->PSSetConstantBuffers(spot ? 9 : 8, 1, m_constants.GetAddressOf());
    gpu->PSSetShaderResources(spot ? 5 : 4, 1, m_view.GetAddressOf());
    gpu->PSSetSamplers(spot ? 2 : 1, 1, m_comparisonSampler.GetAddressOf());
    if (spot) gpu->VSSetConstantBuffers(9, 1, m_constants.GetAddressOf());
    return true;
}

void PlayerDepthShadow::unbindFloor()
{
    auto* gpu = Renderer::GetDeviceContext();
    ID3D11ShaderResourceView* view = nullptr;
    ID3D11Buffer* constants = nullptr;
    gpu->PSSetShaderResources(4, 1, &view);
    ID3D11SamplerState* sampler = nullptr;
    gpu->PSSetSamplers(1, 1, &sampler);
    gpu->PSSetConstantBuffers(8, 1, &constants);
}

void PlayerDepthShadow::unbindSpot()
{
    auto* gpu = Renderer::GetDeviceContext();
    ID3D11ShaderResourceView* view = nullptr;
    ID3D11Buffer* constants = nullptr;
    ID3D11SamplerState* sampler = nullptr;
    gpu->PSSetShaderResources(5, 1, &view);
    gpu->PSSetSamplers(2, 1, &sampler);
    gpu->PSSetConstantBuffers(9, 1, &constants);
    gpu->VSSetConstantBuffers(9, 1, &constants);
}
