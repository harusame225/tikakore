#include "HumanActor.h"
#include "CHumanMesh.h"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr float MODEL_BASE_SCALE = 0.35f;
    constexpr float MOTION_BLEND_SECONDS = 0.12f;
    constexpr float WALK_START_SPEED = 4.0f;
    constexpr float WALK_REFERENCE_SPEED = 75.0f;
}

void HumanActor::init()
{
    CHumanMesh mesh;
    mesh.Init(Color(0.20f, 0.65f, 0.95f, 1.0f));
    m_bindVertices = mesh.GetVertices();
    m_renderer.Init(mesh);

    MATERIAL material{};
    material.Diffuse = Color(1.0f, 1.0f, 1.0f, 1.0f);
    material.Ambient = Color(0.6f, 0.6f, 0.6f, 1.0f);
    material.Emission = Color(0.12f, 0.20f, 0.28f, 1.0f);
    material.TextureEnable = FALSE;
    m_material.Create(material);

    // A missing or unreadable clip leaves that motion in the bind pose.
    m_idle.load("assets/motions/idle.motion");
    m_walk.load("assets/motions/walk.motion");
}

void HumanActor::reset()
{
    m_walking = false;
    m_motionTime = 0.0f;
    m_blendTime = MOTION_BLEND_SECONDS;
    m_pose = m_idle.evaluate(m_motionTime);
    m_blendFrom = m_pose;
    applyPose();
}

void HumanActor::update(uint64_t deltaMicroseconds, float distanceMoved)
{
    const float seconds = static_cast<float>(deltaMicroseconds) / 1000000.0f;
    if (seconds <= 0.0f) return;
    const float speed = distanceMoved / seconds;
    const bool walking = speed >= WALK_START_SPEED;
    if (walking != m_walking)
    {
        m_walking = walking;
        m_motionTime = 0.0f;
        m_blendTime = 0.0f;
        m_blendFrom = m_pose;
    }

    const float dt = std::min(seconds, 0.05f);
    const auto& clip = m_walking ? m_walk : m_idle;
    const float rate = m_walking ? std::clamp(speed / WALK_REFERENCE_SPEED, 0.25f, 2.0f) : 1.0f;
    m_motionTime = std::fmod(m_motionTime + dt * rate, clip.duration());
    m_pose = clip.evaluate(m_motionTime);
    m_blendTime = std::min(m_blendTime + dt, MOTION_BLEND_SECONDS);
    const float blend = m_blendTime / MOTION_BLEND_SECONDS;
    if (blend < 1.0f)
    {
        const auto blendAngle = [blend](float start, float end)
        {
            return start + std::remainder(end - start, 2.0f * PI) * blend;
        };
        for (size_t joint = 0; joint < m_pose.size(); ++joint)
        {
            auto& pose = m_pose[joint];
            const auto& from = m_blendFrom[joint];
            pose.pos = Vector3::Lerp(from.pos, pose.pos, blend);
            pose.scale = Vector3::Lerp(from.scale, pose.scale, blend);
            pose.rot = Vector3(blendAngle(from.rot.x, pose.rot.x),
                blendAngle(from.rot.y, pose.rot.y), blendAngle(from.rot.z, pose.rot.z));
        }
    }
    applyPose();
}

void HumanActor::applyPose()
{
    const auto skin = m_skeleton.makeSkinMatrices(m_pose);
    m_vertices = m_bindVertices;
    for (auto& vertex : m_vertices)
    {
        // The source mesh is rigidly weighted to one joint per vertex.
        const auto& matrix = skin[vertex.BoneIndex[0]];
        vertex.Position = Vector3::Transform(vertex.Position, matrix);
        vertex.Normal = Vector3::TransformNormal(vertex.Normal, matrix);
        if (vertex.Normal.LengthSquared() > 1e-8f)
            vertex.Normal.Normalize();
    }
    const auto foot = std::min_element(m_vertices.begin(), m_vertices.end(),
        [](const VERTEX_3D& a, const VERTEX_3D& b) { return a.Position.y < b.Position.y; });
    m_footOffset = -foot->Position.y;
    m_renderer.Modify(m_vertices);
}

void HumanActor::draw(const SRT& pose, float modelScale)
{
    // GM31 faces +Z. CarEscape's forward direction is -Z.
    Matrix4x4 world = Matrix4x4::CreateTranslation(0.0f, m_footOffset, 0.0f)
        * Matrix4x4::CreateScale(MODEL_BASE_SCALE * modelScale)
        * Matrix4x4::CreateRotationY(PI) * pose.GetMatrix();
    Renderer::SetWorldMatrix(&world);
    m_material.SetGPU();
    m_renderer.Draw();
}
