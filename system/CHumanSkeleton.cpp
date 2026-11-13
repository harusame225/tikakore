#include "CHumanSkeleton.h"

const std::array<int, CHumanSkeleton::JOINTCOUNT> CHumanSkeleton::s_JointParent = { {
    -1,                 // 0  ROOT        （親なし）
    JOINT_ROOT,         // 1  HIP         腰
    JOINT_HIP,          // 2  SPINE       背骨
    JOINT_SPINE,        // 3  HEAD        頭

    JOINT_SPINE,        // 4  SHOULDER_L  左肩
    JOINT_SHOULDER_L,   // 5  ELBOW_L     左ひじ
    JOINT_ELBOW_L,      // 6  FIST_L      左こぶし

    JOINT_SPINE,        // 7  SHOULDER_R  右肩
    JOINT_SHOULDER_R,   // 8  ELBOW_R     右ひじ
    JOINT_ELBOW_R,      // 9  FIST_R      右こぶし

    JOINT_HIP,          // 10 THIGH_L     左もも
    JOINT_THIGH_L,      // 11 KNEE_L      左ひざ
    JOINT_KNEE_L,       // 12 SHOE_L      左靴

    JOINT_HIP,          // 13 THIGH_R     右もも
    JOINT_THIGH_R,      // 14 KNEE_R      右ひざ
    JOINT_KNEE_R        // 15 SHOE_R      右靴
} };

CHumanSkeleton::CHumanSkeleton()
{
    const auto bind = globalPose(bindPose());
    for (int joint = 0; joint < JOINTCOUNT; ++joint)
        m_inverseBindPose[joint] = bind[joint].Invert();
}

CHumanSkeleton::SkinMatrices CHumanSkeleton::globalPose(const Pose& pose)
{
    SkinMatrices global;
    for (int joint = 0; joint < JOINTCOUNT; ++joint)
    {
        const Matrix4x4 local = pose[joint].GetMatrix();
        const int parent = s_JointParent[joint];
        global[joint] = parent < 0 ? local : local * global[parent];
    }
    return global;
}

CHumanSkeleton::SkinMatrices CHumanSkeleton::makeSkinMatrices(const Pose& pose) const
{
    auto matrices = globalPose(pose);
    for (int joint = 0; joint < JOINTCOUNT; ++joint)
        matrices[joint] = m_inverseBindPose[joint] * matrices[joint];
    return matrices;
}

const std::array<SRT, CHumanSkeleton::JOINTCOUNT> CHumanSkeleton::s_DefaultJointSRT = { {
        //  scale         rot             pos                 pivot
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(0, 0, 0),   Vector3(0, 0, 0) }, // 0: ROOT
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(0, 0, 0),   Vector3(0, 0, 0) }, // 1: HIP
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(0, 10, 0),  Vector3(0, 0, 0) }, // 2: SPINE
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(0, 40, 0),  Vector3(0, 0, 0) }, // 3: HEAD
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(-20, 32, 0),Vector3(0, 0, 0) }, // 4: SHOULDER_L
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(-7, -22, 0),Vector3(0, 0, 0) }, // 5: ELBOW_L
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(-5, -17, 0),Vector3(0, 0, 0) }, // 6: FIST_L
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(20, 32, 0), Vector3(0, 0, 0) }, // 7: SHOULDER_R
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(7, -22, 0), Vector3(0, 0, 0) }, // 8: ELBOW_R
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(5, -17, 0), Vector3(0, 0, 0) }, // 9: FIST_R
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(-9, 0, 0),  Vector3(0, 0, 0) }, // 10: THIGH_L
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(-2, -38, 0),Vector3(0, 0, 0) }, // 11: KNEE_L
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(-1, -34, 0),Vector3(0, 0, 0) }, // 12: SHOE_L
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(9, 0, 0),   Vector3(0, 0, 0) }, // 13: THIGH_R
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(2, -38, 0), Vector3(0, 0, 0) }, // 14: KNEE_R
    { Vector3(1, 1, 1), Vector3(0, 0, 0), Vector3(1, -34, 0), Vector3(0, 0, 0) }  // 15: SHOE_R
} };
