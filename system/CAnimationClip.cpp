#include "CAnimationClip.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <string>
#include <utility>

bool CAnimationClip::load(const std::filesystem::path& path)
{
    std::error_code error;
    if (std::filesystem::file_size(path, error) > 4 * 1024 * 1024 || error)
        return false;

    std::ifstream file(path);
    file.imbue(std::locale::classic());
    CAnimationClip loaded;
    std::string magic, name;
    int version{}, loop{}, joints{}, channels{};
    float fps{};
    if (!(file >> magic >> version >> std::quoted(name) >> fps >> loaded.m_duration >> loop >> joints >> channels) ||
        magic != "GM31_MOTION" || version != 1 || name.empty() || name.size() > 64 ||
        !std::isfinite(fps) || fps < 1.0f || fps > 240.0f ||
        !std::isfinite(loaded.m_duration) || loaded.m_duration < 0.01f || loaded.m_duration > 60.0f ||
        (loop != 0 && loop != 1) || joints != CHumanSkeleton::JOINTCOUNT ||
        channels != static_cast<int>(CHANNELS.size()))
        return false;

    int totalKeys = 0;
    for (int joint = 0; joint < joints; ++joint)
    {
        for (int channel = 0; channel < channels; ++channel)
        {
            std::string jointName, channelName;
            int count{};
            if (!(file >> jointName >> channelName >> count) || jointName != CHumanSkeleton::JointNames[joint] ||
                channelName != CHANNELS[channel] || count < 0 || count > 4096 || (totalKeys += count) > 100000)
                return false;

            auto& curve = loaded.m_curves[joint][channel];
            curve.reserve(count);
            for (int index = 0; index < count; ++index)
            {
                Key key;
                int interpolation{}, tangentMode{};
                if (!(file >> key.time >> key.value >> interpolation >> tangentMode >> key.inTangent >> key.outTangent) ||
                    interpolation < 0 || interpolation > 2 || tangentMode < 0 || tangentMode > 4 ||
                    !std::isfinite(key.time) || !std::isfinite(key.value) ||
                    !std::isfinite(key.inTangent) || !std::isfinite(key.outTangent) ||
                    key.time < 0.0f || key.time > loaded.m_duration + 0.00001f ||
                    (!curve.empty() && key.time - curve.back().time <= 0.0001f) ||
                    std::abs(key.value) > 10000.0f || std::abs(key.inTangent) > 100000.0f ||
                    std::abs(key.outTangent) > 100000.0f ||
                    (channel >= 6 && (key.value < 0.1f || key.value > 5.0f)))
                    return false;
                key.interpolation = static_cast<Interpolation>(interpolation);
                curve.push_back(key);
            }
        }
    }

    std::string end, extra;
    if (!(file >> end) || end != "END" || (file >> extra))
        return false;

    *this = std::move(loaded);
    return true;
}

float CAnimationClip::sample(const Curve& curve, float time, float defaultValue)
{
    if (curve.empty()) return defaultValue;
    if (time <= curve.front().time) return curve.front().value;
    if (time >= curve.back().time) return curve.back().value;

    const auto right = std::upper_bound(curve.begin(), curve.end(), time,
        [](float t, const Key& key) { return t < key.time; });
    const auto& left = *(right - 1);
    const float interval = right->time - left.time;
    const float u = (time - left.time) / interval;
    switch (left.interpolation)
    {
    case Interpolation::Step:
        return left.value;
    case Interpolation::Linear:
        return std::lerp(left.value, right->value, u);
    case Interpolation::Hermite:
    {
        const float u2 = u * u;
        const float u3 = u2 * u;
        return (2.0f * u3 - 3.0f * u2 + 1.0f) * left.value
            + (u3 - 2.0f * u2 + u) * interval * left.outTangent
            + (-2.0f * u3 + 3.0f * u2) * right->value
            + (u3 - u2) * interval * right->inTangent;
    }
    }
    return left.value;
}

CHumanSkeleton::Pose CAnimationClip::evaluate(float time) const
{
    return evaluate(time, CHumanSkeleton::bindPose());
}

CHumanSkeleton::Pose CAnimationClip::evaluate(float time, const CHumanSkeleton::Pose& base) const
{
    auto pose = base;
    if (!std::isfinite(time)) return pose;
    for (int joint = 0; joint < CHumanSkeleton::JOINTCOUNT; ++joint)
    {
        auto& srt = pose[joint];
        const std::array<float*, CHANNELS.size()> values{
            &srt.pos.x, &srt.pos.y, &srt.pos.z, &srt.rot.x, &srt.rot.y, &srt.rot.z,
            &srt.scale.x, &srt.scale.y, &srt.scale.z
        };
        for (size_t channel = 0; channel < values.size(); ++channel)
            *values[channel] = sample(m_curves[joint][channel], time, *values[channel]);
    }
    return pose;
}
