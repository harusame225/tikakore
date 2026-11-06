#include "CollisionParticleSystem.h"

#include <algorithm>
#include <cmath>

#include "renderer.h"
#include "SphereDrawer.h"

namespace
{
	constexpr float GRAVITY = 70.0f;
	constexpr float MAX_DELTA_SECONDS = 0.05f;
	// 接続攻撃の火花。衝突時（28粒）より少数・小さめ・短時間にする。
	constexpr int ATTACK_PARTICLES_PER_HIT = 6;
	constexpr float ATTACK_SPEED_SCALE = 0.45f;
	constexpr float ATTACK_LIFE_SCALE = 0.5f;
	constexpr float ATTACK_SIZE_SCALE = 0.5f;

    // 納品報酬の虹色粒は、敵撃破時より少数・小さめ・短時間にする。
    constexpr int DEFEAT_PARTICLE_COUNT = 42;
    constexpr int DELIVERY_REWARD_PARTICLE_COUNT = 7;
    constexpr float DELIVERY_REWARD_LIFE_SCALE = 0.4f;
    constexpr float DELIVERY_REWARD_SIZE_SCALE = 0.55f;
    constexpr float RAINBOW_MIN_SPEED = 24.0f;
    constexpr float RAINBOW_MAX_SPEED = 42.0f;
    constexpr float RAINBOW_MIN_RISE_SPEED = 10.0f;
    constexpr float RAINBOW_MAX_RISE_SPEED = 20.0f;
    constexpr float RAINBOW_MIN_LIFE = 1.5f;
    constexpr float RAINBOW_MAX_LIFE = 2.0f;
    constexpr float RAINBOW_MIN_SIZE = 2.0f;
    constexpr float RAINBOW_MAX_SIZE = 3.5f;
    constexpr float RAINBOW_DRAG = 1.1f;
    const std::array<Vector3, 7> RAINBOW_COLORS
    {{
        {1.0f, 0.12f, 0.16f}, // 赤
        {1.0f, 0.48f, 0.08f}, // 橙
        {1.0f, 0.92f, 0.10f}, // 黄
        {0.15f, 1.0f, 0.28f}, // 緑
        {0.10f, 0.88f, 1.0f}, // 水色
        {0.22f, 0.30f, 1.0f}, // 青
        {0.85f, 0.18f, 1.0f}  // 紫
    }};

	float randomRange(
		std::mt19937& random,
		float minimum,
		float maximum)
	{
		std::uniform_real_distribution<float> distribution(minimum, maximum);
		return distribution(random);
	}

	Vector3 normalizeOrUp(const Vector3& value)
	{
		const float lengthSquared =
			value.x * value.x +
			value.y * value.y +
			value.z * value.z;

		if (lengthSquared <= 0.0001f)
		{
			return Vector3(0.0f, 1.0f, 0.0f);
		}

		return value * (1.0f / std::sqrt(lengthSquared));
	}
}

void CollisionParticleSystem::Emit(
	const Vector3& position,
	const Vector3& impactDirection)
{
	EmitBurst(position, impactDirection, PARTICLES_PER_HIT, 1.0f, 1.0f, 1.0f);
}

void CollisionParticleSystem::EmitAttachedAttack(
    const Vector3& position, const Vector3& impactDirection, uint64_t hits)
{
    // 低FPSでまとめて攻撃しても、固定プールを超える無駄な生成を避ける。
    const int count = static_cast<int>(std::min<uint64_t>(hits,
        PARTICLE_MAX / ATTACK_PARTICLES_PER_HIT)) * ATTACK_PARTICLES_PER_HIT;
    EmitBurst(position, impactDirection, count, ATTACK_SPEED_SCALE, ATTACK_LIFE_SCALE, ATTACK_SIZE_SCALE);
}

void CollisionParticleSystem::EmitEnemyDefeat(const Vector3& position)
{
    EmitRainbowBurst(position, DEFEAT_PARTICLE_COUNT, 1.0f, 1.0f);
}

void CollisionParticleSystem::EmitDeliveryReward(const Vector3& position)
{
    EmitRainbowBurst(position, DELIVERY_REWARD_PARTICLE_COUNT,
        DELIVERY_REWARD_LIFE_SCALE, DELIVERY_REWARD_SIZE_SCALE);
}

void CollisionParticleSystem::EmitRainbowBurst(const Vector3& position,
    int count, float lifeScale, float sizeScale)
{
    count = std::clamp(count, 0, static_cast<int>(PARTICLE_MAX));
    const float angleOffset = randomRange(m_random, 0.0f, PI * 2.0f);
    for (int i = 0; i < count; ++i)
    {
        Particle& particle = m_particles[m_nextParticle];
        m_nextParticle = (m_nextParticle + 1) % PARTICLE_MAX;
        // 全方向へ均等に広げつつ、小さな揺らぎで輪郭を柔らかくする。
        const float angle = angleOffset + PI * 2.0f *
            (static_cast<float>(i) + randomRange(m_random, -0.3f, 0.3f)) / count;
        const Vector3 outward(std::cos(angle), 0.0f, std::sin(angle));
        particle.position = position + outward * randomRange(m_random, 0.0f, 4.0f);
        particle.velocity = outward * randomRange(m_random, RAINBOW_MIN_SPEED, RAINBOW_MAX_SPEED);
        particle.velocity.y = randomRange(m_random, RAINBOW_MIN_RISE_SPEED, RAINBOW_MAX_RISE_SPEED);
        particle.life = randomRange(m_random, RAINBOW_MIN_LIFE, RAINBOW_MAX_LIFE) * lifeScale;
        particle.initialLife = particle.life;
        particle.size = randomRange(m_random, RAINBOW_MIN_SIZE, RAINBOW_MAX_SIZE) * sizeScale;
        particle.tint = RAINBOW_COLORS[static_cast<size_t>(i) % RAINBOW_COLORS.size()];
        particle.softRainbow = true;
        particle.active = true;
    }
}

void CollisionParticleSystem::EmitBurst(const Vector3& position, const Vector3& impactDirection,
    int count, float speedScale, float lifeScale, float sizeScale)
{
	Vector3 impact = normalizeOrUp(impactDirection);

	for (int particleIndex = 0;
		particleIndex < count;
		++particleIndex)
	{
		Particle& particle = m_particles[m_nextParticle];
		m_nextParticle = (m_nextParticle + 1) % PARTICLE_MAX;

		const float angle = randomRange(m_random, 0.0f, PI * 2.0f);
		Vector3 randomDirection(
			std::cos(angle),
			randomRange(m_random, 0.25f, 1.0f),
			std::sin(angle));

		// 衝突方向を少し混ぜ、完全な円形よりも当たった向きが伝わる飛び方にする。
		Vector3 direction = normalizeOrUp(
			randomDirection + impact * randomRange(m_random, 0.15f, 0.45f));

		particle.softRainbow = false; // 再利用した虹色粒の動きを火花へ戻す。
		particle.position = position;
		particle.velocity =
			direction * (randomRange(m_random, 45.0f, 100.0f) * speedScale);
		particle.life = randomRange(m_random, 0.35f, 0.85f) * lifeScale;
		particle.initialLife = particle.life;
		particle.size = randomRange(m_random, 1.5f, 4.0f) * sizeScale;
		particle.active = true;
	}
}

void CollisionParticleSystem::Update(uint64_t deltaMicroseconds)
{
	const float deltaSeconds = std::min(
		static_cast<float>(deltaMicroseconds) / 1000000.0f,
		MAX_DELTA_SECONDS);

	for (Particle& particle : m_particles)
	{
		if (!particle.active)
		{
			continue;
		}

		particle.life -= deltaSeconds;
		if (particle.life <= 0.0f)
		{
			particle.active = false;
			continue;
		}

        if (particle.softRainbow)
        {
            // 重力で落とさず、減速しながら浮かせる。指数減衰で滑らかに止まる。
            const float drag = std::max(RAINBOW_DRAG, 0.0f);
            const float damping = std::exp(-drag * deltaSeconds);
            const float travelTime = drag > 0.0001f ? (1.0f - damping) / drag : deltaSeconds;
            particle.position += particle.velocity * travelTime;
            particle.velocity = particle.velocity * damping;
        }
        else
        {
            particle.velocity.y -= GRAVITY * deltaSeconds;
            particle.position += particle.velocity * deltaSeconds;
        }
	}
}

void CollisionParticleSystem::Draw() const
{
	Renderer::SetBlendState(BS_ADDITIVE);

	for (const Particle& particle : m_particles)
	{
		if (!particle.active || particle.initialLife <= 0.0f)
		{
			continue;
		}

		const float lifeRate = std::clamp(
			particle.life / particle.initialLife,
			0.0f,
			1.0f);

		// 発生直後は黄色、消える直前は赤へ変化させる。
		Color color(
			1.0f,
			0.2f + lifeRate * 0.8f,
			0.05f,
			lifeRate);

        if (particle.softRainbow)
            color = Color(particle.tint.x, particle.tint.y, particle.tint.z, lifeRate);

        // 虹色粒は少し膨らみながら透過。火花は従来どおり縮小する。
        const float drawSize = particle.size * (particle.softRainbow
            ? 0.8f + (1.0f - lifeRate) * 0.4f : 0.35f + lifeRate * 0.65f);

		SphereDrawerDraw(
			drawSize,
			color,
			particle.position.x,
			particle.position.y,
			particle.position.z);
	}

	// 通常描画へ影響を残さないよう、既定の半透明合成へ戻す。
	Renderer::SetBlendState(BS_ALPHABLEND);
}

void CollisionParticleSystem::Clear()
{
	for (Particle& particle : m_particles)
	{
		particle.active = false;
	}

	m_nextParticle = 0;
}
