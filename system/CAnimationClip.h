#pragma once

#include <array>
#include <filesystem>
#include <vector>
#include "CHumanSkeleton.h"

class CAnimationClip
{
public:
    // GM31_MOTION 1 uses seconds and the same joint names as the skeleton.
    bool load(const std::filesystem::path& path);
    float duration() const { return m_duration; }
    CHumanSkeleton::Pose evaluate(float time) const;
    CHumanSkeleton::Pose evaluate(float time, const CHumanSkeleton::Pose& base) const;

private:
    enum class Interpolation { Step, Linear, Hermite };
    struct Key
    {
        float time{};
        float value{};
        float inTangent{};
        float outTangent{};
        Interpolation interpolation{};
    };

    using Curve = std::vector<Key>;
    static constexpr std::array<const char*, 9> CHANNELS{
        "PosX", "PosY", "PosZ", "RotX", "RotY", "RotZ", "SclX", "SclY", "SclZ"
    };
    static float sample(const Curve& curve, float time, float defaultValue);

    float m_duration{1.0f};
    std::array<std::array<Curve, CHANNELS.size()>, CHumanSkeleton::JOINTCOUNT> m_curves;
};
