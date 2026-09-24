#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace FollowerAttack
{
    // FPSのマイクロ秒を使い、低FPSでも端数と複数回分の攻撃を失わない。
    inline float damageForElapsed(uint64_t deltaMicroseconds, uint64_t& elapsedMicroseconds,
        float intervalSeconds, float thrownDamage, float damageMultiplier, uint64_t* hitCount = nullptr)
    {
        if (hitCount) *hitCount = 0;
        if (!std::isfinite(intervalSeconds) || intervalSeconds <= 0.0f ||
            !std::isfinite(thrownDamage) || !std::isfinite(damageMultiplier)) return 0.0f;
        const uint64_t interval = static_cast<uint64_t>(std::llround(
            std::clamp(static_cast<double>(intervalSeconds), 0.000001, 86400.0) * 1000000.0));
        double ticks = static_cast<double>(deltaMicroseconds / interval) +
            static_cast<double>(elapsedMicroseconds / interval);
        const uint64_t remainder = deltaMicroseconds % interval + elapsedMicroseconds % interval;
        ticks += static_cast<double>(remainder / interval);
        elapsedMicroseconds = remainder % interval;
        if (hitCount && thrownDamage > 0.0f && damageMultiplier > 0.0f)
        {
            const uint64_t maximum = std::numeric_limits<uint64_t>::max();
            *hitCount = ticks >= static_cast<double>(maximum) ? maximum : static_cast<uint64_t>(ticks);
        }
        return static_cast<float>(ticks) * std::max(thrownDamage, 0.0f) *
            std::max(damageMultiplier, 0.0f);
    }
}
