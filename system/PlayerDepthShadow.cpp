#include "PlayerDepthShadow.h"

#include <algorithm>

namespace
{
    struct ShadowConstants
    {
        DirectX::XMFLOAT4X4 lightViewProjection;
        DirectX::XMFLOAT4 lightPosition;
    };
}

bool PlayerDepthShadow::create()
{
    auto* device = Renderer::GetDevice();
    D3D11_TEXTURE2D_DESC texture{};
    texture.Width = texture.Height = Resolution;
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
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    return SUCCEEDED(device->CreateRasterizerState(&raster, &m_raster));
}

bool PlayerDepthShadow::render(const Vector3& light, const Vector3& feet, float height,
    const std::function<void()>& drawCaster)
{
    using namespace DirectX;
    const Vector3 focus(feet.x, feet.y + height * 0.5f, feet.z);
    if (height <= 0 || light.y <= focus.y) return false;

    // Crop the lens around the animated player, while keeping the lamp fixed in world space.
    const float distance = (focus - light).Length();
    const float radius = std::max(height * 1.25f, 2.0f);
    const float nearZ = std::max(0.1f, distance - 3.0f * radius);
    const float distanceToGround = (light.y + 1.0f) * distance / (light.y - focus.y);
    const float farZ = std::max(distance, distanceToGround) + 3.0f * radius;
    const float widthAtNear = 2.0f * radius * nearZ / distance;
    const XMMATRIX view = XMMatrixLookAtLH(light, focus, XMVectorSet(0, 0, 1, 0));
    const XMMATRIX projection = XMMatrixPerspectiveLH(widthAtNear, widthAtNear, nearZ, farZ);
    ShadowConstants constants{};
    XMStoreFloat4x4(&constants.lightViewProjection, XMMatrixTranspose(view * projection));
    constants.lightPosition = XMFLOAT4(light.x, light.y, light.z, 1);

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

    unbindFloor();
    gpu->OMSetRenderTargets(0, nullptr, m_depth.Get());
    gpu->ClearDepthStencilView(m_depth.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    gpu->OMSetDepthStencilState(nullptr, 0); // LESS, depth writes enabled.
    gpu->RSSetState(m_raster.Get());
    const D3D11_VIEWPORT mapViewport{0, 0, float(Resolution), float(Resolution), 0, 1};
    gpu->RSSetViewports(1, &mapViewport);
    gpu->VSSetConstantBuffers(8, 1, m_constants.GetAddressOf());
    drawCaster();

    gpu->OMSetRenderTargets(1, color.GetAddressOf(), depth.Get());
    gpu->OMSetDepthStencilState(depthState.Get(), stencilRef);
    gpu->RSSetState(raster.Get());
    gpu->RSSetViewports(viewportCount, &viewport);
    ID3D11Buffer* empty = nullptr;
    gpu->VSSetConstantBuffers(8, 1, &empty);
    gpu->PSSetConstantBuffers(8, 1, m_constants.GetAddressOf());
    gpu->PSSetShaderResources(4, 1, m_view.GetAddressOf());
    return true;
}

void PlayerDepthShadow::unbindFloor()
{
    auto* gpu = Renderer::GetDeviceContext();
    ID3D11ShaderResourceView* view = nullptr;
    ID3D11Buffer* constants = nullptr;
    gpu->PSSetShaderResources(4, 1, &view);
    gpu->PSSetConstantBuffers(8, 1, &constants);
}
