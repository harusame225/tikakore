#pragma once
#include "InsectWalk.h"
#include "FrogModelParts.h"

namespace FrogWalk
{
inline constexpr float STRIDE = 8.0f;
inline constexpr float SWING = 0.24f;
inline constexpr float FOOT_LIFT = 0.7f;
struct LimbPose { float yaw{}, lift{}; };

inline LimbPose limbPose(std::size_t part, const InsectWalk::Gait& gait)
{
    if (part == 0 || part >= PARTS.size()) return {};
    // 左前＋右後、右前＋左後をそれぞれ同じ位相にし、組同士は半周期ずらす。
    const float phase = gait.phase() + ((part == 1 || part == 4) ? 0.0f : InsectWalk::TAU * 0.5f);
    const float side = (part == 1 || part == 3) ? -1.0f : 1.0f;
    const float raised = (std::max)(0.0f, std::sin(phase));
    // 水平に振るので指先が床へ沈まない。遊脚だけを持ち上げる。
    return {side * SWING * -std::cos(phase) * gait.weight(),
        FOOT_LIFT * raised * raised * gait.weight()};
}
}
