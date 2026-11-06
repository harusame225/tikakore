#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>

#include "commontypes.h"

// 衝突・接続攻撃の火花と、敵撃破・納品報酬時の虹色パーティクル。
// 描画には既存のSphereDrawerを使うため、追加の画像ファイルは不要。
class CollisionParticleSystem
{
public:
	void Emit(const Vector3& position, const Vector3& impactDirection);
	// 接続攻撃専用の小さな火花。通常衝突の設定は変更しない。
	void EmitAttachedAttack(const Vector3& position, const Vector3& impactDirection, uint64_t hits = 1);
	// 敵の撃破位置から虹色の粒をゆっくり広げる。
	void EmitEnemyDefeat(const Vector3& position);
	// 報酬のフォロワーが飛び出す位置で、小さな虹色の粒を散らす。
	void EmitDeliveryReward(const Vector3& position);
	void Update(uint64_t deltaMicroseconds);
	void Draw() const;
	void Clear();

private:
	void EmitBurst(const Vector3& position, const Vector3& impactDirection,
		int count, float speedScale, float lifeScale, float sizeScale);
	void EmitRainbowBurst(const Vector3& position, int count, float lifeScale, float sizeScale);
	struct Particle
	{
		Vector3 position{ 0.0f, 0.0f, 0.0f };
		Vector3 velocity{ 0.0f, 0.0f, 0.0f };
		float life = 0.0f;
		float initialLife = 0.0f;
		float size = 1.0f;
		bool active = false;
		bool softRainbow = false;
		Vector3 tint{ 1.0f, 1.0f, 1.0f };
	};

	static constexpr std::size_t PARTICLE_MAX = 256;
	static constexpr int PARTICLES_PER_HIT = 28;

	std::array<Particle, PARTICLE_MAX> m_particles{};
	std::size_t m_nextParticle = 0;
	std::mt19937 m_random{ 0xCA225EEDu };
};
