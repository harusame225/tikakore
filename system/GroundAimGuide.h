#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>
#include "renderer.h"
#include "CShader.h"

// 地面に沿った照準と細い線。光の芯とガウス状のにじみを同じ描画で加算する。
class GroundAimGuide
{
    static constexpr int GRID_DIVISIONS = 24;
    static constexpr int LINE_DIVISIONS = 32;
    static constexpr float BLOOM_SIGMA = 1.0f;
    static constexpr float RING_HALF_WIDTH = 0.45f;
    static constexpr UINT MAX_VERTICES = GRID_DIVISIONS * GRID_DIVISIONS * 6;
    struct Parameters
    {
        float radius{}, extent{}, lineLength{}, halfWidth{};
    };
    CShader m_shader;
    ComPtr<ID3D11Buffer> m_vertices, m_parameters;
    ComPtr<ID3D11DepthStencilState> m_depthReadOnly;
    ComPtr<ID3D11RasterizerState> m_noCulling;
    ComPtr<ID3D11BlendState> m_additive;
    std::vector<VERTEX_3D> m_cpuVertices;
    bool m_ready{};

    void append(const Vector3& position, const Vector2& uv, const Color& color)
    {
        VERTEX_3D vertex{};
        vertex.Position = position;
        vertex.Normal = Vector3(0, 1, 0);
        vertex.Diffuse = color;
        vertex.TexCoord = uv;
        m_cpuVertices.push_back(vertex);
    }

    void draw(const Parameters& parameters)
    {
        if (!m_ready || m_cpuVertices.empty()) return;
        auto* context = Renderer::GetDeviceContext();
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context->Map(m_vertices.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
        std::memcpy(mapped.pData, m_cpuVertices.data(), m_cpuVertices.size() * sizeof(VERTEX_3D));
        context->Unmap(m_vertices.Get(), 0);

        ComPtr<ID3D11DepthStencilState> oldDepth;
        ComPtr<ID3D11RasterizerState> oldRaster;
        ComPtr<ID3D11BlendState> oldBlend;
        ComPtr<ID3D11Buffer> oldParameters;
        UINT stencilRef{}, sampleMask{};
        float blendFactor[4]{};
        context->OMGetDepthStencilState(oldDepth.GetAddressOf(), &stencilRef);
        context->RSGetState(oldRaster.GetAddressOf());
        context->OMGetBlendState(oldBlend.GetAddressOf(), blendFactor, &sampleMask);
        context->PSGetConstantBuffers(10, 1, oldParameters.GetAddressOf());
        context->OMSetDepthStencilState(m_depthReadOnly.Get(), 0);
        context->RSSetState(m_noCulling.Get());
        context->OMSetBlendState(m_additive.Get(), nullptr, 0xffffffff);
        context->UpdateSubresource(m_parameters.Get(), 0, nullptr, &parameters, 0, 0);
        context->PSSetConstantBuffers(10, 1, m_parameters.GetAddressOf());

        m_shader.SetGPU();
        Matrix4x4 world = Matrix4x4::Identity;
        Renderer::SetWorldMatrix(&world);
        const UINT stride = sizeof(VERTEX_3D), offset = 0;
        context->IASetVertexBuffers(0, 1, m_vertices.GetAddressOf(), &stride, &offset);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->Draw(static_cast<UINT>(m_cpuVertices.size()), 0);

        // 後続の煙・火花・半透明表示へ設定を持ち越さない。
        context->PSSetConstantBuffers(10, 1, oldParameters.GetAddressOf());
        context->OMSetDepthStencilState(oldDepth.Get(), stencilRef);
        context->RSSetState(oldRaster.Get());
        context->OMSetBlendState(oldBlend.Get(), blendFactor, sampleMask);
    }

public:
    void Init()
    {
        m_ready = false;
        auto* device = Renderer::GetDevice();
        D3D11_BUFFER_DESC vertices{};
        vertices.ByteWidth = MAX_VERTICES * sizeof(VERTEX_3D);
        vertices.Usage = D3D11_USAGE_DYNAMIC;
        vertices.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        vertices.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        D3D11_BUFFER_DESC parameters{};
        parameters.ByteWidth = sizeof(Parameters);
        parameters.Usage = D3D11_USAGE_DEFAULT;
        parameters.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        D3D11_DEPTH_STENCIL_DESC depth{};
        depth.DepthEnable = TRUE;
        depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode = D3D11_FILL_SOLID;
        raster.CullMode = D3D11_CULL_NONE;
        raster.DepthClipEnable = TRUE;
        D3D11_BLEND_DESC blend{};
        auto& target = blend.RenderTarget[0];
        target.BlendEnable = TRUE;
        target.SrcBlend = D3D11_BLEND_SRC_ALPHA;
        target.DestBlend = D3D11_BLEND_ONE;
        target.BlendOp = D3D11_BLEND_OP_ADD;
        target.SrcBlendAlpha = D3D11_BLEND_ZERO;
        target.DestBlendAlpha = D3D11_BLEND_ONE;
        target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(device->CreateBuffer(&vertices, nullptr, m_vertices.ReleaseAndGetAddressOf())) ||
            FAILED(device->CreateBuffer(&parameters, nullptr, m_parameters.ReleaseAndGetAddressOf())) ||
            FAILED(device->CreateDepthStencilState(&depth, m_depthReadOnly.ReleaseAndGetAddressOf())) ||
            FAILED(device->CreateRasterizerState(&raster, m_noCulling.ReleaseAndGetAddressOf())) ||
            FAILED(device->CreateBlendState(&blend, m_additive.ReleaseAndGetAddressOf()))) return;
        m_cpuVertices.reserve(MAX_VERTICES);
        m_ready = m_shader.Create("shader/groundGuideVS.hlsl", "shader/groundGuidePS.hlsl");
    }

    template<class Ground>
    void DrawRing(const Vector3& center, float radius, const Color& color,
        Ground ground, float heightOffset)
    {
        if (!m_ready || radius <= 0.0f) return;
        // にじみの末端まで含めた平面を分割し、段差や斜面の高さを頂点ごとに調べる。
        const float extent = radius + RING_HALF_WIDTH + BLOOM_SIGMA * 4.0f;
        m_cpuVertices.clear();
        const auto vertex = [&](int x, int z)
        {
            const Vector2 uv(static_cast<float>(x) / GRID_DIVISIONS,
                static_cast<float>(z) / GRID_DIVISIONS);
            Vector3 point = center + Vector3((uv.x * 2.0f - 1.0f) * extent, 0,
                (uv.y * 2.0f - 1.0f) * extent);
            point.y = ground(point) + heightOffset;
            append(point, uv, color);
        };
        for (int z = 0; z < GRID_DIVISIONS; ++z)
            for (int x = 0; x < GRID_DIVISIONS; ++x)
            {
                vertex(x, z); vertex(x + 1, z); vertex(x + 1, z + 1);
                vertex(x, z); vertex(x + 1, z + 1); vertex(x, z + 1);
            }
        draw({radius, extent, 0.0f, RING_HALF_WIDTH});
    }

    template<class Ground>
    void DrawLine(const Vector3& from, const Vector3& to, const Color& color,
        float width, Ground ground, float heightOffset)
    {
        if (!m_ready) return;
        const Vector3 offset = to - from;
        const float length = std::sqrt(offset.x * offset.x + offset.z * offset.z);
        if (length <= 0.001f) return;
        const float halfWidth = std::max(width, 1.0f) * 0.25f;
        const float extent = halfWidth + BLOOM_SIGMA * 4.0f;
        const Vector3 side(-offset.z / length, 0, offset.x / length);
        m_cpuVertices.clear();
        const auto vertex = [&](int sample, float sign)
        {
            const float t = static_cast<float>(sample) / LINE_DIVISIONS;
            Vector3 point = from + offset * t + side * (sign * extent);
            point.y = ground(point) + heightOffset;
            append(point, Vector2(t, sign * 0.5f + 0.5f), color);
        };
        for (int i = 0; i < LINE_DIVISIONS; ++i)
        {
            vertex(i, -1); vertex(i + 1, -1); vertex(i + 1, 1);
            vertex(i, -1); vertex(i + 1, 1); vertex(i, 1);
        }
        draw({0.0f, extent, length, halfWidth});
    }
};
