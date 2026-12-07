#pragma once
#include "../system/InsectWalk.h"
#include "../system/InsectModelParts.h"
#include "../system/transform.h"

// 通常描画と影で同じ関節姿勢を使用し、描画回数では歩行を進めない。
template<class Visit>
void forEachInsectDrawPose(const SRT& root, const InsectWalk::Gait& gait,
    const std::array<InsectWalk::ModelPart, 7>& parts, float stride, Visit&& visit)
{
    const auto rootMatrix = root.GetMatrix();
    for (std::size_t i = 0; i < parts.size(); ++i)
    {
        const auto& part = parts[i];
        const auto limb = InsectWalk::limbPose(i, gait, part.reach, stride);
        SRT pose = root;
        // 支点は胴体に固定する。投擲中の傾きにもモデル全体が追従する。
        pose.pos = Vector3::Transform(Vector3(part.x, part.y, part.z), rootMatrix);
        pose.pivot = Vector3(0, 0, 0);
        pose.rot.y += limb.yaw;
        pose.rot.z += limb.roll;
        visit(part.meshId, pose);
    }
}

template<class Visit>
void forEachBeetleDrawPose(const SRT& root, const InsectWalk::Gait& gait,
    float headPitch, Visit&& visit)
{
    forEachInsectDrawPose(root, gait, InsectWalk::BEETLE_PARTS, InsectWalk::BEETLE_STRIDE, visit);
    const auto& head = InsectWalk::BEETLE_HEAD;
    SRT pose = root;
    pose.pos = Vector3::Transform(Vector3(head.x, head.y, head.z), root.GetMatrix());
    pose.pivot = Vector3(0, 0, 0);
    pose.rot.x += headPitch;
    visit(head.meshId, pose);
}
