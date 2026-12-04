#include "DustParticleSystem.h"

void DustParticleSystem::Init()
{
    auto* device = Renderer::GetDevice();
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    if (FAILED(device->CreateDepthStencilState(&depth, m_depthReadOnly.ReleaseAndGetAddressOf())) ||
        FAILED(device->CreateRasterizerState(&raster, m_noCulling.ReleaseAndGetAddressOf()))) return;

    m_mesh.Init(1, 1, 1.0f, 1.0f, Color(1, 1, 1, 1), Vector3(0, 0, -1));
    m_renderer.Init(m_mesh);
    MATERIAL material{};
    material.Diffuse = Color(1, 1, 1, 1);
    m_ready = m_material.Create(material) &&
        m_shader.Create("shader/unlitTextureVS.hlsl", "shader/dustPS.hlsl");
}

void DustParticleSystem::Draw(const Matrix4x4& view)
{
    if (!m_ready) return;
    // カメラの奥から順に合成する。俯瞰でも背面追従でも平面がカメラを向く。
    const auto& particles = m_pool.particles();
    std::array<std::size_t, Dust::MAX_PARTICLES> order{};
    std::array<float, Dust::MAX_PARTICLES> depths{};
    std::size_t count = 0;
    for (std::size_t i = 0; i < particles.size(); ++i)
    {
        const auto& p = particles[i];
        if (!p.active || p.alpha() <= 0.0f) continue;
        order[count++] = i;
        depths[i] = p.position.x * view._13 + p.position.y * view._23 +
            p.position.z * view._33 + view._43;
    }
    if (count == 0) return;
    std::sort(order.begin(), order.begin() + count,
        [&](std::size_t a, std::size_t b) { return depths[a] > depths[b]; });

    auto* context = Renderer::GetDeviceContext();
    ComPtr<ID3D11DepthStencilState> previousDepth;
    ComPtr<ID3D11RasterizerState> previousRaster;
    ComPtr<ID3D11BlendState> previousBlend;
    UINT stencilRef{}, sampleMask{};
    float blendFactor[4]{};
    context->OMGetDepthStencilState(previousDepth.GetAddressOf(), &stencilRef);
    context->RSGetState(previousRaster.GetAddressOf());
    context->OMGetBlendState(previousBlend.GetAddressOf(), blendFactor, &sampleMask);
    context->OMSetDepthStencilState(m_depthReadOnly.Get(), 0);
    context->RSSetState(m_noCulling.Get());
    Renderer::SetBlendState(BS_ALPHABLEND);
    m_shader.SetGPU();

    // ビュー行列の逆回転で、画面の右・上と煙の平面を一致させる。
    Matrix4x4 facing = view.Transpose();
    facing._14 = facing._24 = facing._34 = 0.0f;
    facing._41 = facing._42 = facing._43 = 0.0f;
    facing._44 = 1.0f;
    for (std::size_t drawIndex = 0; drawIndex < count; ++drawIndex)
    {
        const auto& p = particles[order[drawIndex]];
        Matrix4x4 world = Matrix4x4::CreateScale(p.size()) *
            Matrix4x4::CreateRotationZ(p.rotation) * facing;
        world._41 = p.position.x;
        world._42 = p.position.y;
        world._43 = p.position.z;
        Renderer::SetWorldMatrix(&world);
        m_material.SetDiffuse(Color(0.70f, 0.63f, 0.50f, p.alpha()));
        m_material.Update();
        m_material.SetGPU();
        m_renderer.Draw();
    }

    context->OMSetDepthStencilState(previousDepth.Get(), stencilRef);
    context->RSSetState(previousRaster.Get());
    context->OMSetBlendState(previousBlend.Get(), blendFactor, sampleMask);
}
