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

		particle.velocity.y -= GRAVITY * deltaSeconds;
		particle.position += particle.velocity * deltaSeconds;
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

		const float drawSize =
			particle.size * (0.35f + lifeRate * 0.65f);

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
