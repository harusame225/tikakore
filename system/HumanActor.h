#pragma once

#include <cstdint>
#include "CAnimationClip.h"
#include "CMaterial.h"
#include "CMeshRenderer.h"

class HumanActor
{
public:
    void init();
    void reset();
    void update(uint64_t deltaMicroseconds, float distanceMoved);
    void draw(const SRT& pose, float modelScale);

private:
    void applyPose();

    CHumanSkeleton m_skeleton;
    CMeshRenderer m_renderer;
    CMaterial m_material;
    CAnimationClip m_idle;
    CAnimationClip m_walk;
    std::vector<VERTEX_3D> m_bindVertices;
    std::vector<VERTEX_3D> m_vertices;
    CHumanSkeleton::Pose m_pose{};
    CHumanSkeleton::Pose m_blendFrom{};
    float m_footOffset{};
    float m_motionTime{};
    float m_blendTime{};
    bool m_walking{};
};
