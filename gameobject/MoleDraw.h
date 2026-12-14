#pragma once
#include "../system/MoleWalk.h"
#include "../system/transform.h"

// 通常描画とすべての影描画で、同じ姿勢を使用する。
template<class Visit>
void forEachMoleDrawPose(const SRT& root, const MoleWalk::Gait& gait, Visit&& visit)
{
    const float c = std::cos(root.rot.y), s = std::sin(root.rot.y);
    for (std::size_t i = 0; i < MoleWalk::PARTS.size(); ++i)
    {
        const auto& part = MoleWalk::PARTS[i];
        const auto limb = MoleWalk::limbPose(i, gait);
        SRT pose = root;
        pose.rot.x += limb.pitch;
        pose.rot.y += limb.yaw;
        const float x = part.x * root.scale.x, z = part.z * root.scale.z;
        pose.pos = root.pos + Vector3(x * c + z * s,
            (part.y + limb.lift) * root.scale.y, -x * s + z * c);
        visit(part.meshId, pose);
    }
}
