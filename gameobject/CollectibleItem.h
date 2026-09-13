#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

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
		DefeatedEnemy
	};

	static const CollectibleItemSettings& getSettings();

	explicit CollectibleItem(
		IScene* scene,
		int requiredFollowerCount = 0,
		VisualType visualType = VisualType::Humanoid)
		: gameobject(scene)
		, m_requiredFollowerCount(requiredFollowerCount)
		, m_visualType(visualType)
	{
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
	bool isTransporting() const;
	bool isDelivered() const;
	VisualType getVisualType() const
	{
		return m_visualType;
	}

	int getAttachedFollowerCount() const;
	int getRequiredFollowerCount() const;
	int getMaximumFollowerCount() const;
	bool hasMaximumFollowerCount() const;
	int getAttachmentSlot(size_t followerIndex) const;
	Vector3 getAttachmentPosition(
		size_t followerIndex,
		float attachmentRadius) const;

	const std::vector<size_t>& getAttachedFollowerIndices() const
	{
		return m_attachedFollowerIndices;
	}

private:
	State m_state{ State::WaitingForFollowers };
	int m_requiredFollowerCount{ 0 };
	VisualType m_visualType{ VisualType::Humanoid };
	std::vector<size_t> m_attachedFollowerIndices;
};
