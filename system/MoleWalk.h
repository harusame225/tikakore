#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "MoleModelParts.h"

// 拡大前のモデル単位で移動距離を測り、大きさが変わっても歩き方を維持する。
namespace MoleWalk
{
inline constexpr float TAU = 6.28318530718f;
inline constexpr float STRIDE_LENGTH = 24.0f;
inline constexpr float ARM_SWING = 0.30f;
inline constexpr float LEG_SWING = 0.42f;

class Gait
{
public:
    void reset() { m_phase = m_weight = m_digWeight = 0.0f; }

    void dig(float progress)
    {
        m_phase = TAU * 3.0f * progress;
        m_digWeight = std::clamp(std::min(progress, 1.0f - progress) * 8.0f, 0.0f, 1.0f);
    }

    float digWeight() const { return m_digWeight; }
    float phase() const { return m_phase; }

    void advance(uint64_t microseconds, float distance)
    {
        if (microseconds == 0) return;
        const float seconds = static_cast<float>(microseconds) * 0.000001f;
        const bool moving = std::isfinite(distance) && distance > 0.00001f;
        const float target = moving ? 1.0f : 0.0f;
        m_weight = target + (m_weight - target) * std::exp(-16.0f * seconds);
        if (moving)
            m_phase = std::fmod(m_phase + std::fmod(distance, STRIDE_LENGTH) * TAU / STRIDE_LENGTH, TAU);
        else if (m_weight < 0.0001f)
            reset();
    }

    float swing() const { return std::sin(m_phase) * m_weight; }

private:
    float m_phase{};
    float m_weight{};
    float m_digWeight{};
};

struct LimbPose { float pitch{}, lift{}, yaw{}; };

inline LimbPose limbPose(std::size_t part, const Gait& gait)
{
    if (part == 0) return {};
    // 対角の手足を同時に動かし、左右の手足を交互に振る。
    const float sign = (part == 1 || part == 4) ? 1.0f : -1.0f;
    if (part < 3 && gait.digWeight() > 0.0f)
    {
        // 左右半周期ずらし、前に伸ばした爪を外へ払いながら下ろす。
        const float w = gait.digWeight();
        const float sweep = sign * std::sin(gait.phase());
        const float raise = sign * std::cos(gait.phase());
        return {w * (0.28f + 0.46f * raise), w * (0.48f + 0.32f * raise),
            sign * w * (0.27f + 0.55f * sweep)};
    }
    const float pitch = sign * gait.swing() * (part < 3 ? ARM_SWING : LEG_SWING);
    const auto& model = PARTS[part];
    // 回転後の部位の下端を安全側に見積もり、つま先や爪が床より下に出ないようにする。
    const float lowest = model.y + model.minY * std::cos(pitch) - model.reach * std::abs(std::sin(pitch));
    return {pitch, std::max(0.0f, -lowest)};
}
}
