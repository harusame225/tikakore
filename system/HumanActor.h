#pragma once

#include <cstdint>
#include "CAnimationClip.h"
#include "CMaterial.h"
#include "CMeshRenderer.h"

class HumanActor
{
public:
    static constexpr float DEFAULT_MODEL_SCALE = 0.25f;

    void init();
    void reset();
    void beginThrow();
    void cancelThrow();
    bool hasThrowMotion() const { return m_hasThrowMotion; }
    bool update(uint64_t deltaMicroseconds, float distanceMoved, float throwYaw = 0.0f);
    void draw(const SRT& pose, float modelScale);
    Vector3 rightHandPosition(const SRT& pose, float modelScale) const;
    static float bodyRadius();
    float standingHeight() const { return m_standingHeight; }

private:
    bool isWindingUpThrow() const;
    void applyPose();
    Matrix4x4 worldMatrix(const SRT& pose, float modelScale) const;

    CHumanSkeleton m_skeleton;
    CMeshRenderer m_renderer;
    CMaterial m_material;
    CAnimationClip m_idle;
    CAnimationClip m_walk;
    CAnimationClip m_throw;
    std::vector<VERTEX_3D> m_bindVertices;
    std::vector<VERTEX_3D> m_vertices;
    CHumanSkeleton::Pose m_blendFrom{};
    CHumanSkeleton::Pose m_locomotionPose{};
    CHumanSkeleton::Pose m_pose{};
    Vector3 m_rightHandPosition{};
    float m_standingHeight{};
    float m_footOffset{};
    float m_motionTime{};
    float m_blendTime{};
    bool m_walking{};
    bool m_hasThrowMotion{};
    bool m_throwing{};
    uint64_t m_throwElapsed{};
    float m_throwYaw{};
    float m_throwFacingWeight{};
};
