#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "MoleModelParts.h"

// Distance is measured in unscaled model units, so size changes preserve the gait.
namespace MoleWalk
{
inline constexpr float TAU = 6.28318530718f;
inline constexpr float STRIDE_LENGTH = 24.0f;
inline constexpr float ARM_SWING = 0.30f;
inline constexpr float LEG_SWING = 0.42f;

class Gait
{
public:
    void reset() { m_phase = m_weight = 0.0f; }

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
};

struct LimbPose { float pitch{}, lift{}; };

inline LimbPose limbPose(std::size_t part, const Gait& gait)
{
    if (part == 0) return {};
    // Diagonal pairs move together; left/right limbs alternate.
    const float sign = (part == 1 || part == 4) ? 1.0f : -1.0f;
    const float pitch = sign * gait.swing() * (part < 3 ? ARM_SWING : LEG_SWING);
    const auto& model = PARTS[part];
    // Conservative lower bound of the rotated part keeps toes/claws above the floor.
    const float lowest = model.y + model.minY * std::cos(pitch) - model.reach * std::abs(std::sin(pitch));
    return {pitch, std::max(0.0f, -lowest)};
}
}
