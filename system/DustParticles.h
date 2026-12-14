#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <unordered_map>

// 描画APIから独立した砂煙の発生・寿命管理。時間はマイクロ秒で受け取る。
namespace Dust
{
struct Point { float x{}, y{}, z{}; };
struct Style
{
    float intervalSeconds;
    float sizeRadiusMultiplier;
    float opacity;
};

// 調整箇所：発生間隔、足元の半径に対する初期サイズ、最大不透明度。
inline constexpr Style PLAYER{0.075f, 0.60f, 0.40f};
inline constexpr Style MOLE{0.060f, 0.75f, 0.40f};
inline constexpr std::size_t MAX_PARTICLES = 256;
inline constexpr int MAX_EMISSIONS_PER_FRAME = 4;

struct Particle
{
    Point position{}, velocity{};
    float age{}, lifetime{}, initialSize{}, opacity{}, rotation{};
    bool active{};

    float progress() const { return std::clamp(age / lifetime, 0.0f, 1.0f); }
    float size() const { return initialSize * (1.0f + progress() * 1.5f); }
    float alpha() const
    {
        // 発生直後の急な出現を避け、寿命の終わりには完全に透明にする。
        const float t = progress();
        return opacity * std::min(t / 0.12f, 1.0f) * (1.0f - t);
    }
};

class Pool
{
public:
    void clear()
    {
        m_particles = {};
        m_remainders.clear();
        m_next = 0;
    }

    void update(uint64_t microseconds)
    {
        const float seconds = static_cast<float>(microseconds) * 0.000001f;
        for (auto& p : m_particles)
        {
            if (!p.active) continue;
            p.age += seconds;
            if (p.age >= p.lifetime) { p.active = false; continue; }
            // 速度の積分も指数減衰に合わせ、フレームレートによる差を抑える。
            const float damping = std::exp(-2.0f * seconds);
            const float travel = (1.0f - damping) * 0.5f;
            p.position.x += p.velocity.x * travel;
            p.position.y += p.velocity.y * travel;
            p.position.z += p.velocity.z * travel;
            p.velocity.x *= damping;
            p.velocity.y *= damping;
            p.velocity.z *= damping;
        }
    }

    // 前足が外へ払う側の地表から、土を斜め上へ飛ばす。
    void emitDig(Point ground, float radius, float yaw, unsigned before, unsigned after)
    {
        if (after <= before || radius <= 0.0f) return;
        const unsigned count = std::min<unsigned>(after - before, MAX_EMISSIONS_PER_FRAME);
        for (unsigned i = 0; i < count; ++i)
        {
            const float side = ((after - 1 - i) / 4) % 2 == 0 ? -1.0f : 1.0f;
            const float angle = yaw - side * random(0.55f, 1.4f);
            const float x = -std::sin(angle) * radius, z = -std::cos(angle) * radius;
            auto& p = m_particles[m_next];
            m_next = (m_next + 1) % m_particles.size();
            p.position = {ground.x + x * 0.72f, ground.y + radius * 0.22f, ground.z + z * 0.72f};
            p.velocity = {x * 2.4f, random(1.2f, 2.1f) * radius, z * 2.4f};
            p.age = 0.0f;
            p.lifetime = random(0.38f, 0.64f);
            p.initialSize = radius * random(0.55f, 0.9f);
            p.opacity = 0.55f;
            p.rotation = random(0.0f, 6.2831853f);
            p.active = true;
        }
    }

    void emitTrail(const void* source, Point before, Point after, float radius,
        const Style& style, uint64_t microseconds)
    {
        if (microseconds == 0) return;
        double& remainder = m_remainders[source];
        const float dx = after.x - before.x, dz = after.z - before.z;
        const float distance = std::hypot(dx, dz);
        if (!std::isfinite(distance) || !std::isfinite(after.y) ||
            !std::isfinite(radius) || radius <= 0.0f || distance <= 0.001f ||
            distance > std::max(radius * 8.0f, 80.0f))
        {
            // 静止中は蓄積しない。転送や再配置の区間にも煙を引かない。
            remainder = 0.0;
            return;
        }
        const double seconds = static_cast<double>(microseconds) * 0.000001;
        const double interval = std::max(static_cast<double>(style.intervalSeconds), 0.001);
        const double previous = remainder;
        const double total = previous + seconds;
        const double emissions = std::floor(total / interval);
        remainder = std::fmod(total, interval);
        const int count = static_cast<int>(std::min(emissions,
            static_cast<double>(MAX_EMISSIONS_PER_FRAME)));
        const float sideX = -dz / distance, sideZ = dx / distance;
        for (int i = 0; i < count; ++i)
        {
            // 低FPSでも一箇所に重ねず、移動区間の発生時刻に沿って置く。
            const float t = static_cast<float>(std::clamp(
                ((emissions - count + i + 1) * interval - previous) / seconds, 0.0, 1.0));
            auto& p = m_particles[m_next];
            m_next = (m_next + 1) % m_particles.size();
            const float spread = random(-0.45f, 0.45f) * radius;
            p.position = {before.x + dx * t + sideX * spread - dx / distance * radius * 0.35f,
                before.y + (after.y - before.y) * t + radius * 0.16f,
                before.z + dz * t + sideZ * spread - dz / distance * radius * 0.35f};
            const float drift = random(0.8f, 1.4f) * radius;
            p.velocity = {-dx / distance * drift + sideX * spread,
                random(1.0f, 1.8f) * radius, -dz / distance * drift + sideZ * spread};
            p.lifetime = random(0.4f, 0.8f);
            p.initialSize = radius * style.sizeRadiusMultiplier * random(0.8f, 1.2f);
            p.opacity = std::clamp(style.opacity, 0.0f, 1.0f);
            p.rotation = random(0.0f, 6.2831853f);
            p.age = static_cast<float>(seconds * (1.0f - t));
            p.active = p.age < p.lifetime;
        }
    }

    const std::array<Particle, MAX_PARTICLES>& particles() const { return m_particles; }

private:
    float random(float low, float high)
    {
        return std::uniform_real_distribution<float>(low, high)(m_random);
    }
    std::array<Particle, MAX_PARTICLES> m_particles{};
    std::unordered_map<const void*, double> m_remainders;
    std::size_t m_next{};
    std::mt19937 m_random{0xD0575EEDu};
};
}
