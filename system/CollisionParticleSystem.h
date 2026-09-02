#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>

#include "commontypes.h"

// 車同士の衝突位置から火花を飛ばす簡易パーティクルシステム。
// 描画には既存のSphereDrawerを使うため、追加の画像ファイルは不要。
class CollisionParticleSystem
{
public:
	void Emit(const Vector3& position, const Vector3& impactDirection);
	void Update(uint64_t deltaMicroseconds);
	void Draw() const;
	void Clear();

private:
	struct Particle
	{
		Vector3 position{ 0.0f, 0.0f, 0.0f };
		Vector3 velocity{ 0.0f, 0.0f, 0.0f };
		float life = 0.0f;
		float initialLife = 0.0f;
		float size = 1.0f;
		bool active = false;
	};

	static constexpr std::size_t PARTICLE_MAX = 256;
	static constexpr int PARTICLES_PER_HIT = 28;

	std::array<Particle, PARTICLE_MAX> m_particles{};
	std::size_t m_nextParticle = 0;
	std::mt19937 m_random{ 0xCA225EEDu };
};
