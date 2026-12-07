#pragma once
#include "../system/FrogWalk.h"
#include "../system/transform.h"

// 本体描画とすべての影で同じ姿勢を共有する。描画中は歩行を進めない。
template<class Visit>
void forEachFrogDrawPose(const SRT& root, const InsectWalk::Gait& gait, Visit&& visit)
{
    const auto world = root.GetMatrix();
    for (std::size_t i = 0; i < FrogWalk::PARTS.size(); ++i)
    {
        const auto& part = FrogWalk::PARTS[i];
        const auto limb = FrogWalk::limbPose(i, gait);
        SRT pose = root;
        pose.pos = Vector3::Transform(Vector3(part.x, part.y + limb.lift, part.z), world);
        pose.pivot = Vector3(0, 0, 0);
        pose.rot.y += limb.yaw;
        visit(part.meshId, pose);
    }
}
