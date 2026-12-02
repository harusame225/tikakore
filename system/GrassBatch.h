#pragma once
#include "GrassPlacement.h"
#include "CStaticMesh.h"
#include "CMeshRenderer.h"
#include "CMaterial.h"
#include "CShader.h"
#include "CTexture.h"
#include <memory>

// 草と白い花をそれぞれまとめ、最大2回の描画で表示する。
class GrassBatch
{
    class Mesh : public CMesh
    {
    public:
        template<class Ground>
        Mesh(const CStaticMesh& source, const std::vector<GrassPlacement::Instance>& plants, Ground ground)
        {
            const auto& vertices=source.GetVertices();
            const auto& indices=source.GetIndices();
            m_vertices.reserve(vertices.size()*plants.size());
            m_indices.reserve(indices.size()*plants.size());
            for (const auto& plant : plants)
            {
                const auto base=static_cast<uint32_t>(m_vertices.size());
                const auto rotation=Matrix4x4::CreateRotationY(plant.yaw);
                const float scale=plant.height/0.12f;
                const auto world=Matrix4x4::CreateScale(scale)*rotation*
                    Matrix4x4::CreateTranslation(plant.x,ground(plant.x,plant.z),plant.z);
                for (auto vertex : vertices)
                {
                    vertex.Position=Vector3::Transform(vertex.Position,world);
                    vertex.Normal=Vector3::TransformNormal(vertex.Normal,rotation);
                    vertex.Diffuse=Color(plant.tint,plant.tint,plant.tint,1);
                    m_vertices.push_back(vertex);
                }
                for (auto index : indices) m_indices.push_back(base+index);
            }
        }
    };
    struct Batch
    {
        CMeshRenderer mesh;
        CTexture texture;
    };
    std::unique_ptr<Batch> m_grass;
    std::unique_ptr<Batch> m_flowers;
    CMaterial m_material;
    CShader m_shader;
    bool m_ready{};
public:
    template<class Ground>
    bool create(const std::vector<GrassPlacement::Instance>& plants, Ground ground)
    {
        m_ready=false;
        m_grass.reset();
        m_flowers.reset();
        if (plants.empty()) return false;

        // 合計数は変えず、使用モデルとテクスチャごとに分ける。
        std::vector<GrassPlacement::Instance> grass, flowers;
        for (const auto& plant : plants)
            (plant.kind==GrassPlacement::Kind::WhiteFlower ? flowers : grass).push_back(plant);

        const auto build=[&](const auto& instances, const char* model, const char* texture,
            std::unique_ptr<Batch>& target)
        {
            if (instances.empty()) return true;
            CStaticMesh source;
            source.Load(model,"assets/model/");
            if (source.GetVertices().empty() || source.GetIndices().empty()) return false;
            Mesh mesh(source,instances,ground);
            auto batch=std::make_unique<Batch>();
            batch->mesh.Init(mesh);
            if (!batch->texture.Load(texture)) return false;
            target=std::move(batch);
            return true;
        };
        MATERIAL material{};
        material.Diffuse=material.Ambient=Color(1,1,1,1);
        material.TextureEnable=TRUE;
        m_ready=m_material.Create(material) &&
            m_shader.Create("shader/spotActorVS.hlsl","shader/spotActorPS.hlsl") &&
            build(grass,"assets/model/grass_small_lite.obj","assets/model/grass_basecolor.png",m_grass) &&
            build(flowers,"assets/model/flower_white_small_lite.obj","assets/model/flower_white_basecolor.png",m_flowers);
        return m_ready;
    }
    void draw()
    {
        if (!m_ready) return;
        auto world=Matrix4x4::CreateScale(1.0f);
        Renderer::SetWorldMatrix(&world);
        m_shader.SetGPU(); m_material.SetGPU();
        if (m_grass) { m_grass->texture.SetGPU(); m_grass->mesh.Draw(); }
        if (m_flowers) { m_flowers->texture.SetGPU(); m_flowers->mesh.Draw(); }
    }
};
