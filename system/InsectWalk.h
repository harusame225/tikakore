#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace InsectWalk
{
inline constexpr float TAU = 6.28318530718f;
// 拡大前のモデル単位。1周期に進む距離と、遊脚の持ち上げ量。
inline constexpr float ANT_STRIDE = 6.0f;
inline constexpr float BEETLE_STRIDE = 4.0f;
inline constexpr float LOCUST_STRIDE = 3.6f;
inline constexpr float FOOT_LIFT = 0.65f;
inline constexpr float MAX_CYCLES_PER_SECOND = 6.0f;

class Gait
{
public:
    void reset(float phase = 0.0f)
    {
        m_phase = std::isfinite(phase) ? std::fmod(phase, TAU) : 0.0f;
        m_weight = 0.0f;
        m_hasPosition = m_wasGrounded = false;
    }

    void advance(uint64_t microseconds, float distance, float stride = ANT_STRIDE)
    {
        if (microseconds == 0) return;
        const float seconds = static_cast<float>(microseconds) * 0.000001f;
        const bool moving = std::isfinite(distance) && distance > 0.0001f &&
            std::isfinite(stride) && stride > 0.001f;
        const float target = moving ? 1.0f : 0.0f;
        // 発進時は歩幅を広げ、停止時は脚をゆっくり待機姿勢へ戻す。
        m_weight = target + (m_weight - target) * std::exp(-18.0f * seconds);
        if (moving)
        {
            // タイトルの高速横断でも脚が細かく点滅しないよう、再生速度を制限する。
            const float travel = (std::min)(distance, seconds * stride * MAX_CYCLES_PER_SECOND);
            m_phase = std::fmod(m_phase + std::fmod(travel, stride) * TAU / stride, TAU);
        }
        else if (m_weight < 0.0001f)
            m_weight = 0.0f;
    }

    // 衝突解決・運搬後の最終位置から測る。空中移動と着地時の位置補正は歩数に含めない。
    void observe(uint64_t microseconds, float x, float z, float yaw, float scale,
        bool grounded, float stride = ANT_STRIDE)
    {
        if (microseconds == 0) return;
        const bool valid = std::isfinite(x) && std::isfinite(z) && std::isfinite(yaw) &&
            std::isfinite(scale) && scale > 0.0001f;
        if (!valid) { reset(); return; }
        float distance = 0.0f;
        if (grounded && m_hasPosition && m_wasGrounded)
        {
            distance = std::hypot(x - m_x, z - m_z) / scale;
            // その場で向きを変える際も、脚を運んで旋回する。
            distance += std::abs(std::remainder(yaw - m_yaw, TAU)) * 3.0f;
            // リスポーンなどの瞬間移動で歩行を高速再生しない。
            if (distance > stride * 4.0f) distance = 0.0f;
        }
        if (!grounded) reset();
        else advance(microseconds, distance, stride);
        m_x = x; m_z = z; m_yaw = yaw;
        m_hasPosition = true;
        m_wasGrounded = grounded;
    }

    float phase() const { return m_phase; }
    float weight() const { return m_weight; }

private:
    float m_phase{}, m_weight{};
    float m_x{}, m_z{}, m_yaw{};
    bool m_hasPosition{}, m_wasGrounded{};
};

struct LimbPose { float yaw{}, roll{}; };

inline LimbPose limbPose(std::size_t part, const Gait& gait, float reach, float stride)
{
    if (part == 0 || reach <= 0.0f) return {};
    // 左前・左後・右中をA組、右前・右後・左中をB組にして半周期ずらす。
    const float phase = gait.phase() + (part % 2 == 0 ? TAU * 0.5f : 0.0f);
    const float side = part <= 3 ? -1.0f : 1.0f;
    const float swing = -std::cos(phase);
    const float raised = (std::max)(0.0f, std::sin(phase));
    const float angle = std::asin((std::min)(0.40f, stride * 0.25f / reach));
    // 遊脚だけを持ち上げ、支持脚の高さは変えない。着地時の上下速度もゼロにする。
    return {side * angle * swing * gait.weight(),
        side * FOOT_LIFT / reach * raised * raised * gait.weight()};
}
}
