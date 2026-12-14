#pragma once

#include "DustParticles.h"
#include "CPlaneMesh.h"
#include "CMeshRenderer.h"
#include "CMaterial.h"
#include "CShader.h"

// プレイヤーとモグラ用の砂煙。火花・水のプールや描画設定とは共有しない。
class DustParticleSystem
{
public:
    void Init();
    void Clear() { m_pool.clear(); }
    void Update(uint64_t microseconds) { m_pool.update(microseconds); }
    void EmitTrail(const void* source, const Vector3& before, const Vector3& after,
        float radius, const Dust::Style& style, uint64_t microseconds)
    {
        m_pool.emitTrail(source, {before.x, before.y, before.z},
            {after.x, after.y, after.z}, radius, style, microseconds);
    }
    void EmitDig(const Vector3& ground, float radius, float yaw, unsigned before, unsigned after)
    {
        m_pool.emitDig({ground.x, ground.y, ground.z}, radius, yaw, before, after);
    }
    void Draw(const Matrix4x4& view);

private:
    Dust::Pool m_pool;
    CPlaneMesh m_mesh;
    CMeshRenderer m_renderer;
    CShader m_shader;
    CMaterial m_material;
    ComPtr<ID3D11DepthStencilState> m_depthReadOnly;
    ComPtr<ID3D11RasterizerState> m_noCulling;
    bool m_ready{};
};
