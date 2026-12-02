#pragma once
#include "GrassPlacement.h"
#include "CStaticMesh.h"
#include "CMeshRenderer.h"
#include "CMaterial.h"
#include "CShader.h"
#include "CTexture.h"
#include <memory>

// Static geometry is baked once per map orientation and drawn in one call.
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
    CMeshRenderer m_mesh;
    CMaterial m_material;
    CTexture m_texture;
    CShader m_shader;
    bool m_ready{};
public:
    template<class Ground>
    bool create(const std::vector<GrassPlacement::Instance>& plants, Ground ground)
    {
        if (plants.empty()) return false;
        CStaticMesh source;
        source.Load("assets/model/grass_small_lite.obj","assets/model/");
        Mesh batch(source,plants,ground);
        m_mesh.Init(batch);
        MATERIAL material{};
        material.Diffuse=material.Ambient=Color(1,1,1,1);
        material.TextureEnable=TRUE;
        m_ready=m_material.Create(material) && m_texture.Load("assets/model/grass_basecolor.png") &&
            m_shader.Create("shader/spotActorVS.hlsl","shader/spotActorPS.hlsl");
        return m_ready;
    }
    void draw()
    {
        if (!m_ready) return;
        auto world=Matrix4x4::CreateScale(1.0f);
        Renderer::SetWorldMatrix(&world);
        m_shader.SetGPU(); m_material.SetGPU(); m_texture.SetGPU();
        m_mesh.Draw();
    }
};
