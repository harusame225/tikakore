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

	static const CollectibleItemSettings& getSettings();

	explicit CollectibleItem(IScene* scene)
		: gameobject(scene)
	{
	}

	void update(uint64_t delta) override;
	void draw(uint64_t delta) override;
	void init() override;
	void dispose() override;

	bool tryAttachFollower(size_t followerIndex);
	bool updateTransport(
		const Vector3& targetPosition,
		float transportMoveDistance);
	std::vector<size_t> cancelTransportAndReleaseFollowers();

	bool isAcceptingFollowers() const;
	bool isTransporting() const;
	bool isDelivered() const;

	int getAttachedFollowerCount() const;
	int getRequiredFollowerCount() const;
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
	std::vector<size_t> m_attachedFollowerIndices;
};
