#pragma once

#include <array>
#include "transform.h"

class CHumanSkeleton
{
public:
    enum JOINT
    {
        JOINT_ROOT, JOINT_HIP, JOINT_SPINE, JOINT_HEAD,
        JOINT_SHOULDER_L, JOINT_ELBOW_L, JOINT_FIST_L,
        JOINT_SHOULDER_R, JOINT_ELBOW_R, JOINT_FIST_R,
        JOINT_THIGH_L, JOINT_KNEE_L, JOINT_SHOE_L,
        JOINT_THIGH_R, JOINT_KNEE_R, JOINT_SHOE_R,
        JOINTCOUNT
    };

    using Pose = std::array<SRT, JOINTCOUNT>;
    using SkinMatrices = std::array<Matrix4x4, JOINTCOUNT>;

    static constexpr std::array<const char*, JOINTCOUNT> JointNames{
        "JOINT_ROOT", "JOINT_HIP", "JOINT_SPINE", "JOINT_HEAD",
        "JOINT_SHOULDER_L", "JOINT_ELBOW_L", "JOINT_FIST_L",
        "JOINT_SHOULDER_R", "JOINT_ELBOW_R", "JOINT_FIST_R",
        "JOINT_THIGH_L", "JOINT_KNEE_L", "JOINT_SHOE_L",
        "JOINT_THIGH_R", "JOINT_KNEE_R", "JOINT_SHOE_R"
    };

    CHumanSkeleton();
    static const Pose& bindPose() { return s_DefaultJointSRT; }
    SkinMatrices makeSkinMatrices(const Pose& pose) const;

private:
    static const std::array<int, JOINTCOUNT> s_JointParent;
    static const Pose s_DefaultJointSRT;

    static SkinMatrices globalPose(const Pose& pose);
    SkinMatrices m_inverseBindPose;
};
