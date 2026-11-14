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
    // 車を離す姿勢は throw_right.motion の 7 フレーム目（60 fps）。
    constexpr uint64_t THROW_RELEASE_MICROSECONDS = 116667;
    constexpr float THROW_RELEASE_SECONDS = static_cast<float>(THROW_RELEASE_MICROSECONDS) / 1000000.0f;
    constexpr float THROW_BLEND_IN_SECONDS = 0.06f;
    constexpr float THROW_BLEND_OUT_SECONDS = 0.16f;
    const Vector3 RIGHT_HAND_MESH_CENTER(33.0f, -1.0f, 0.0f);

    void blendJoint(SRT& pose, const SRT& from, float blend)
    {
        pose.pos = Vector3::Lerp(from.pos, pose.pos, blend);
        pose.scale = Vector3::Lerp(from.scale, pose.scale, blend);
        const auto blendAngle = [blend](float start, float end)
        {
            return start + std::remainder(end - start, 2.0f * PI) * blend;
        };
        pose.rot = Vector3(blendAngle(from.rot.x, pose.rot.x),
            blendAngle(from.rot.y, pose.rot.y), blendAngle(from.rot.z, pose.rot.z));
    }
}

void HumanActor::init()
{
    CHumanMesh mesh;
    mesh.Init(Color(0.20f, 0.65f, 0.95f, 1.0f));
    m_bindVertices = mesh.GetVertices();
    const auto [feet, head] = std::minmax_element(m_bindVertices.begin(), m_bindVertices.end(),
        [](const VERTEX_3D& a, const VERTEX_3D& b) { return a.Position.y < b.Position.y; });
    m_standingHeight = (head->Position.y - feet->Position.y) * MODEL_BASE_SCALE;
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
    m_hasThrowMotion = m_throw.load("assets/motions/throw_right.motion") &&
        m_throw.duration() >= THROW_RELEASE_SECONDS + THROW_BLEND_OUT_SECONDS;
}

float HumanActor::bodyRadius()
{
    return CHumanMesh::TORSO_RADIUS * MODEL_BASE_SCALE;
}

void HumanActor::reset()
{
    m_walking = false;
    m_motionTime = 0.0f;
    m_blendTime = MOTION_BLEND_SECONDS;
    cancelThrow();
    m_locomotionPose = m_idle.evaluate(m_motionTime);
    m_pose = m_locomotionPose;
    m_blendFrom = m_pose;
    applyPose();
}

void HumanActor::beginThrow()
{
    m_throwing = true;
    m_throwElapsed = 0;
}

void HumanActor::cancelThrow()
{
    m_throwing = false;
    m_throwFacingWeight = 0.0f;
}

bool HumanActor::isWindingUpThrow() const
{
    return m_hasThrowMotion && m_throwing && m_throwElapsed < THROW_RELEASE_MICROSECONDS;
}

bool HumanActor::update(uint64_t deltaMicroseconds, float distanceMoved, float throwYaw)
{
    const float seconds = static_cast<float>(deltaMicroseconds) / 1000000.0f;
    if (seconds > 0.0f)
    {
        const float speed = distanceMoved / seconds;
        const bool walking = speed >= WALK_START_SPEED;
        if (walking != m_walking)
        {
            m_walking = walking;
            m_motionTime = 0.0f;
            m_blendTime = 0.0f;
            m_blendFrom = m_locomotionPose;
        }

        const float dt = std::min(seconds, 0.05f);
        const auto& clip = m_walking ? m_walk : m_idle;
        const float rate = m_walking ? std::clamp(speed / WALK_REFERENCE_SPEED, 0.25f, 2.0f) : 1.0f;
        m_motionTime = std::fmod(m_motionTime + dt * rate, clip.duration());
        m_locomotionPose = clip.evaluate(m_motionTime);
        m_blendTime = std::min(m_blendTime + dt, MOTION_BLEND_SECONDS);
        const float blend = m_blendTime / MOTION_BLEND_SECONDS;
        if (blend < 1.0f)
            for (size_t joint = 0; joint < m_locomotionPose.size(); ++joint)
                blendJoint(m_locomotionPose[joint], m_blendFrom[joint], blend);
    }
    m_pose = m_locomotionPose;

    bool release = false;
    if (m_throwing && !m_hasThrowMotion)
    {
        // モーションファイルを読み込めない場合も、通常の投擲は実行する。
        cancelThrow();
        release = true;
    }
    if (m_throwing)
    {
        m_throwYaw = throwYaw;
        // 発射フレームでは右手をリリース姿勢まで進め、次の更新から振り抜く。
        const bool windingUp = isWindingUpThrow();
        const uint64_t step = std::min<uint64_t>(deltaMicroseconds, 50000);
        release = windingUp && step >= THROW_RELEASE_MICROSECONDS - m_throwElapsed;
        m_throwElapsed = release ? THROW_RELEASE_MICROSECONDS : m_throwElapsed + step;
        const float time = static_cast<float>(m_throwElapsed) / 1000000.0f;
        const float weight = std::clamp(std::min(time / THROW_BLEND_IN_SECONDS,
            (m_throw.duration() - time) / THROW_BLEND_OUT_SECONDS), 0.0f, 1.0f);
        m_throwFacingWeight = weight;
        // 投擲クリップにキーがない脚などは、待機・歩行の姿勢を使う。
        const auto throwPose = m_throw.evaluate(time, m_pose);
        for (size_t joint = 0; joint < m_pose.size(); ++joint)
            blendJoint(m_pose[joint], throwPose[joint], 1.0f - weight);
        if (time >= m_throw.duration()) cancelThrow();
    }
    applyPose();
    return release;
}

void HumanActor::applyPose()
{
    const auto skin = m_skeleton.makeSkinMatrices(m_pose);
    m_rightHandPosition = Vector3::Transform(RIGHT_HAND_MESH_CENTER, skin[CHumanSkeleton::JOINT_FIST_R]);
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

Matrix4x4 HumanActor::worldMatrix(const SRT& pose, float modelScale) const
{
    // GM31 faces +Z. CarEscape's forward direction is -Z.
    SRT facing = pose;
    facing.rot.y += std::remainder(m_throwYaw - facing.rot.y, 2.0f * PI) * m_throwFacingWeight;
    return Matrix4x4::CreateTranslation(0.0f, m_footOffset, 0.0f)
        * Matrix4x4::CreateScale(MODEL_BASE_SCALE * modelScale)
        * Matrix4x4::CreateRotationY(PI) * facing.GetMatrix();
}

Vector3 HumanActor::rightHandPosition(const SRT& pose, float modelScale) const
{
    return Vector3::Transform(m_rightHandPosition, worldMatrix(pose, modelScale));
}

void HumanActor::draw(const SRT& pose, float modelScale)
{
    Matrix4x4 world = worldMatrix(pose, modelScale);
    Renderer::SetWorldMatrix(&world);
    m_material.SetGPU();
    m_renderer.Draw();
}
