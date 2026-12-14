#pragma once
#include "../system/InsectWalk.h"
#include "../system/transform.h"
#include <array>

namespace Locust
{
// 右手系の元モデルをAssimpで読み込んだ後の関節位置。胴、左5部位、右5部位の順。
struct Part { const char* meshId; float x, y, z; };
inline constexpr std::array<Part, 11> PARTS{{
    {"wander_locust_body.obj", 0.0000000f, 0.0000000f, 0.0000000f},
    {"wander_locust_front_l.obj", -0.9139545f, 2.2477601f, -5.2964778f},
    {"wander_locust_middle_l.obj", -0.9139545f, 2.2477601f, -3.6246095f},
    {"wander_locust_hindthigh_l.obj", -1.2929112f, 1.8866366f, -2.3673648f},
    {"wander_locust_hindshin_l.obj", -3.0182789f, 6.7194496f, 4.1863579f},
    {"wander_locust_wing_l.obj", -1.1145787f, 4.1871269f, -3.0673202f},
    {"wander_locust_front_r.obj", 0.9139545f, 2.2477601f, -5.2964778f},
    {"wander_locust_middle_r.obj", 0.9139545f, 2.2477601f, -3.6246095f},
    {"wander_locust_hindthigh_r.obj", 1.2929112f, 1.8866366f, -2.3673648f},
    {"wander_locust_hindshin_r.obj", 3.0182789f, 6.7194496f, 4.1863579f},
    {"wander_locust_wing_r.obj", 1.1145787f, 4.1871269f, -3.0673202f},
}};

inline float ease(float start, float end, float phase)
{
    const float t = std::clamp((phase - start) / (end - start), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
}

// 影と本体で同じ時刻を参照する。離陸・壁上・着地の進行は移動側で管理する。
template<class Visit>
void forEachLocustDrawPose(const SRT& root, const InsectWalk::Gait& gait, float phase, Visit&& visit)
{
    using Locust::PARTS;
    using Locust::ease;
    const float kick = ease(0, .13f, phase) * (1 - ease(.24f, .70f, phase));
    const float glide = ease(.08f, .30f, phase) * (1 - ease(.72f, .96f, phase));
    const float land = ease(.68f, .82f, phase) * (1 - ease(.82f, 1, phase));
    SRT body = root;
    body.rot.x += .30f * kick - .19f * land;
    visit(PARTS[0].meshId, body);
    const auto world = body.GetMatrix();
    for (std::size_t base : {1u, 6u})
    {
        const float side = base == 1 ? -1.0f : 1.0f;
        const float step = gait.phase() + (base == 1 ? 0 : InsectWalk::TAU * .5f);
        const auto joint = [&](std::size_t index)
        {
            const auto& p = PARTS[index];
            SRT pose = body;
            pose.pivot = Vector3(0, 0, 0);
            pose.pos = Vector3::Transform(Vector3(p.x, p.y, p.z), world);
            return pose;
        };
        // 同じ側の前脚と後脚をそろえ、中脚だけ半周期ずらす。
        for (std::size_t leg = 0; leg < 3; ++leg)
        {
            const float angle = step + (leg == 1 ? InsectWalk::TAU * .5f : 0);
            const float lift = (std::max)(0.0f, std::sin(angle));
            SRT pose = joint(base + leg);
            pose.rot.y -= side * std::cos(angle) * gait.weight() * (leg == 2 ? .13f : .34f);
            pose.rot.z += side * lift * lift * gait.weight() * .24f;
            if (leg == 0) pose.rot.x += .46f * glide - .22f * land;
            if (leg == 1) pose.rot.x -= .40f * glide;
            if (leg == 2) pose.rot.x += .68f * kick + .16f * glide;
            visit(PARTS[base + leg].meshId, pose);
            if (leg != 2) continue;

            // すねは太ももの先端に固定し、蹴り出すときだけ膝を大きく開く。
            const auto& hip = PARTS[base + 2];
            const auto& knee = PARTS[base + 3];
            SRT shin = pose;
            shin.pos = Vector3::Transform(Vector3(knee.x - hip.x, knee.y - hip.y,
                knee.z - hip.z), pose.GetMatrix());
            shin.rot.x -= 1.64f * kick + .48f * glide;
            visit(knee.meshId, shin);
        }
        SRT wing = joint(base + 4);
        wing.rot.y += side * .37f * glide;
        visit(PARTS[base + 4].meshId, wing);
    }
}
