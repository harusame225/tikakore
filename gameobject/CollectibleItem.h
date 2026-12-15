#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include <random>

#include "gameobject.h"

struct CollectibleItemSettings
{
	int requiredFollowerCount;
	float playerSizeMultiplier;
	float attachmentRadiusMultiplier;
	float connectionRadiusMultiplier;
	float transportSpeedMultiplier;
	float fullCapacitySpeedMultiplier;
	float arrivalDistance;
	float labelHeightOffset;
};

// 数値の調整は CollectibleItem.cpp の「お宝の調整」で行う。
struct TreasureSettings
{
	const char* mesh;
	int weight;
	float scale;
	float height;
	float hitRadius;
	float connectionRadius;
	float halfWidth;
	float halfDepth;
	float antGap;
	bool round;
};

struct TreasureSpawn
{
	Vector3 position;
	const TreasureSettings* settings;
};

std::vector<TreasureSpawn> makeTreasureSpawns(
	int stage, const std::vector<Vector3>& spots, std::mt19937& random);

class CollectibleItem final : public gameobject
{
public:
	enum class State
	{
		WaitingForFollowers,
		Transporting,
		Delivered
	};

	enum class VisualType
	{
		Humanoid,
		Treasure,
		DefeatedEnemy
	};

	static const CollectibleItemSettings& getSettings();
	static constexpr uint64_t DELIVERY_ABSORB_DURATION_MICROSECONDS = 420000;

	explicit CollectibleItem(
		IScene* scene,
		int requiredFollowerCount = 0,
		VisualType visualType = VisualType::Humanoid,
		uint64_t transportDelayMicroseconds = 0)
		: gameobject(scene)
		, m_requiredFollowerCount(requiredFollowerCount)
		, m_visualType(visualType)
		, m_initialTransportDelayMicroseconds(transportDelayMicroseconds)
	{
	}

	CollectibleItem(IScene* scene, const TreasureSettings& treasure)
		: CollectibleItem(scene, treasure.weight, VisualType::Treasure)
	{
		m_treasure = &treasure;
	}

	const TreasureSettings* treasure() const { return m_treasure; }
	const char* meshId() const
	{
		if (m_treasure) return m_treasure->mesh;
		return m_visualType == VisualType::DefeatedEnemy ? m_defeatedEnemyMeshId : "man.fbx";
	}

	void update(uint64_t delta) override;
	void draw(uint64_t delta) override;
	void init() override;
	void dispose() override;

	bool tryAttachFollower(size_t followerIndex);
	bool detachFollower(size_t followerIndex);
	bool updateTransport(
		const Vector3& targetPosition,
		const Vector3& transportMove);
	std::vector<size_t> cancelTransportAndReleaseFollowers();

	bool isAcceptingFollowers() const;
	bool isTransportLocked() const { return m_transportDelayRemainingMicroseconds > 0; }
	bool isTransporting() const;
	bool isDelivered() const;
	bool getDrawSRT(SRT& pose) const;
	const char* getDefeatedEnemyMeshId() const { return m_defeatedEnemyMeshId; }
    void setDefeatedEnemyMeshId(const char* id) { m_defeatedEnemyMeshId = id; }

	VisualType getVisualType() const
	{
		return m_visualType;
	}

	int getAttachedFollowerCount() const;
	int getRequiredFollowerCount() const;
	int getMaximumFollowerCount() const;
	bool hasMaximumFollowerCount() const;
	float getOuterRingOffset() const;
	int getAttachmentSlot(size_t followerIndex) const;
	Vector3 getAttachmentPosition(
		size_t followerIndex,
		float attachmentRadius) const;

	const std::vector<size_t>& getAttachedFollowerIndices() const
	{
		return m_attachedFollowerIndices;
	}

private:
	void completeDelivery(const Vector3& targetPosition);

	const TreasureSettings* m_treasure{};
	State m_state{ State::WaitingForFollowers };
	int m_requiredFollowerCount{ 0 };
	VisualType m_visualType{ VisualType::Humanoid };
    const char* m_defeatedEnemyMeshId{"car000.x"};
	uint64_t m_initialTransportDelayMicroseconds{};
	uint64_t m_transportDelayRemainingMicroseconds{};
	SRT m_deliveryStartPose{};
	uint64_t m_deliveryAbsorbRemainingMicroseconds{};
	std::vector<size_t> m_attachedFollowerIndices;
};
