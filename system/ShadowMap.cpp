#include "ShadowMap.h"
#include "renderer.h"
#include "imgui/imgui.h"
#include <algorithm>
#include <cmath>
#include <limits>

bool ShadowMap::create()
{
    release();
    auto* device = Renderer::GetDevice();
    D3D11_TEXTURE2D_DESC texture{};
    texture.Width = texture.Height = RESOLUTION;
    texture.MipLevels = texture.ArraySize = 1;
    texture.Format = DXGI_FORMAT_R32_TYPELESS;
    texture.SampleDesc.Count = 1;
    texture.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device->CreateTexture2D(&texture, nullptr, m_texture.GetAddressOf()))) return false;

    D3D11_DEPTH_STENCIL_VIEW_DESC depth{};
    depth.Format = DXGI_FORMAT_D32_FLOAT;
    depth.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    if (FAILED(device->CreateDepthStencilView(m_texture.Get(), &depth, m_depthView.GetAddressOf()))) return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_R32_FLOAT;
    view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    view.Texture2D.MipLevels = 1;
    if (FAILED(device->CreateShaderResourceView(m_texture.Get(), &view, m_resourceView.GetAddressOf()))) return false;

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
    std::fill_n(sampler.BorderColor, 4, 1.0f);
    sampler.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device->CreateSamplerState(&sampler, m_sampler.GetAddressOf()))) return false;

    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof(Constants);
    buffer.Usage = D3D11_USAGE_DEFAULT;
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(device->CreateBuffer(&buffer, nullptr, m_constants.GetAddressOf()))) return false;

    D3D11_RASTERIZER_DESC rasterizer{};
    rasterizer.FillMode = D3D11_FILL_SOLID;
    rasterizer.CullMode = D3D11_CULL_NONE;
    rasterizer.DepthClipEnable = TRUE;
    rasterizer.DepthBias = 100;
    rasterizer.SlopeScaledDepthBias = 1.5f;
    rasterizer.DepthBiasClamp = 0.003f;
    if (FAILED(device->CreateRasterizerState(&rasterizer, m_rasterizer.GetAddressOf()))) return false;
    D3D11_DEPTH_STENCIL_DESC state{};
    state.DepthEnable = TRUE;
    state.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    state.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    if (FAILED(device->CreateDepthStencilState(&state, m_depthState.GetAddressOf()))) return false;

    m_depthShader.Create("shader/shadowDepthVS.hlsl", "shader/shadowDepthPS.hlsl");
    return m_depthShader.isReady();
}

bool ShadowMap::begin(const Vector3& minimum, const Vector3& maximum, Vector3 lightDirection)
{
    unbind();
    if (!m_settings.enabled || !m_constants || !m_depthState || !m_depthShader.isReady()) return false;
    if (lightDirection.LengthSquared() < 0.0001f) return false;
    lightDirection.Normalize();
    const Vector3 center = (minimum + maximum) * 0.5f;
    const float radius = (maximum - minimum).Length() * 0.5f + 50.0f;
    const Vector3 up = std::abs(lightDirection.y) > 0.98f ? Vector3(0, 0, 1) : Vector3(0, 1, 0);
    // Use the same left-handed convention as Camera. Fit all eight world-space corners.
    const Matrix4x4 lightView = DirectX::XMMatrixLookAtLH(center - lightDirection * (radius + 50.0f), center, up);
    const float limit = (std::numeric_limits<float>::max)();
    Vector3 lower(limit, limit, limit);
    Vector3 upper(-limit, -limit, -limit);
    for (float x : {minimum.x, maximum.x})
        for (float y : {minimum.y, maximum.y})
            for (float z : {minimum.z, maximum.z})
            {
                const Vector3 point = Vector3::Transform(Vector3(x, y, z), lightView);
                lower = Vector3((std::min)(lower.x, point.x), (std::min)(lower.y, point.y), (std::min)(lower.z, point.z));
                upper = Vector3((std::max)(upper.x, point.x), (std::max)(upper.y, point.y), (std::max)(upper.z, point.z));
            }
    const Matrix4x4 lightProjection = DirectX::XMMatrixOrthographicOffCenterLH(
        lower.x - 10.0f, upper.x + 10.0f, lower.y - 10.0f, upper.y + 10.0f,
        (std::max)(0.1f, lower.z - 10.0f), upper.z + 10.0f);
    const Constants constants{
        (lightView * lightProjection).Transpose(),
        Vector4(1.0f / RESOLUTION, m_settings.softness, m_settings.depthBias, m_settings.strength),
        Vector4(1.0f, m_settings.soft ? 1.0f : 0.0f, 0.0f, 0.0f)};
    auto* context = Renderer::GetDeviceContext();
    context->UpdateSubresource(m_constants.Get(), 0, nullptr, &constants, 0, 0);
    context->VSSetConstantBuffers(8, 1, m_constants.GetAddressOf());
    context->PSSetConstantBuffers(8, 1, m_constants.GetAddressOf());

    ID3D11RenderTargetView* targets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, targets, m_savedDepth.GetAddressOf());
    for (size_t i = 0; i < m_savedTargets.size(); ++i) m_savedTargets[i].Attach(targets[i]);
    context->RSGetState(m_savedRasterizer.GetAddressOf());
    context->OMGetDepthStencilState(m_savedDepthState.GetAddressOf(), &m_stencilReference);
    context->OMGetBlendState(m_savedBlend.GetAddressOf(), m_blendFactor, &m_sampleMask);
    m_viewportCount = static_cast<UINT>(m_savedViewports.size());
    context->RSGetViewports(&m_viewportCount, m_savedViewports.data());

    context->OMSetRenderTargets(0, nullptr, m_depthView.Get());
    context->ClearDepthStencilView(m_depthView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    context->OMSetDepthStencilState(m_depthState.Get(), 0);
    context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    context->RSSetState(m_rasterizer.Get());
    const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(RESOLUTION), static_cast<float>(RESOLUTION), 0, 1};
    context->RSSetViewports(1, &viewport);
    m_inDepthPass = true;
    setDepthShader();
    return true;
}

void ShadowMap::setDepthShader()
{
    m_depthShader.SetGPU();
}

void ShadowMap::endDepthPass()
{
    if (!m_inDepthPass) return;
    auto* context = Renderer::GetDeviceContext();
    ID3D11RenderTargetView* targets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    for (size_t i = 0; i < m_savedTargets.size(); ++i) targets[i] = m_savedTargets[i].Get();
    // Detach the writable depth texture before exposing it to the receiver shaders.
    context->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, targets, m_savedDepth.Get());
    context->RSSetViewports(m_viewportCount, m_savedViewports.data());
    context->RSSetState(m_savedRasterizer.Get());
    context->OMSetDepthStencilState(m_savedDepthState.Get(), m_stencilReference);
    context->OMSetBlendState(m_savedBlend.Get(), m_blendFactor, m_sampleMask);
    for (auto& target : m_savedTargets) target.Reset();
    m_savedDepth.Reset();
    m_savedRasterizer.Reset();
    m_savedDepthState.Reset();
    m_savedBlend.Reset();
    m_inDepthPass = false;
    context->PSSetShaderResources(2, 1, m_resourceView.GetAddressOf());
    context->PSSetSamplers(1, 1, m_sampler.GetAddressOf());
}

void ShadowMap::unbind()
{
    endDepthPass();
    auto* context = Renderer::GetDeviceContext();
    ID3D11ShaderResourceView* resource = nullptr;
    ID3D11SamplerState* sampler = nullptr;
    ID3D11Buffer* buffer = nullptr;
    context->PSSetShaderResources(2, 1, &resource);
    context->PSSetSamplers(1, 1, &sampler);
    context->VSSetConstantBuffers(8, 1, &buffer);
    context->PSSetConstantBuffers(8, 1, &buffer);
}

void ShadowMap::release()
{
    unbind();
    m_texture.Reset();
    m_depthView.Reset();
    m_resourceView.Reset();
    m_sampler.Reset();
    m_constants.Reset();
    m_rasterizer.Reset();
    m_depthState.Reset();
}

void ShadowMap::drawDebugUI()
{
    const auto utf8 = [](const char8_t* text) { return reinterpret_cast<const char*>(text); };
    if (ImGui::Begin(utf8(u8"影の設定")))
    {
        ImGui::Checkbox(utf8(u8"デプスシャドウ"), &m_settings.enabled);
        ImGui::Checkbox(utf8(u8"ソフトシャドウ"), &m_settings.soft);
        ImGui::SliderFloat(utf8(u8"影の濃さ"), &m_settings.strength, 0.0f, 1.0f);
        ImGui::SliderFloat(utf8(u8"影のぼかし幅"), &m_settings.softness, 0.25f, 3.0f);
        ImGui::SliderFloat(utf8(u8"深度の補正"), &m_settings.depthBias, 0.0f, 0.001f, "%.5f");
        if (!m_depthState || !m_depthShader.isReady()) ImGui::TextUnformatted(utf8(u8"影の描画リソースを作成できませんでした"));
    }
    ImGui::End();
}
