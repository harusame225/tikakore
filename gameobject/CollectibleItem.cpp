#include "CollectibleItem.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>

namespace
{
	// ===== お宝の調整（ステージ1・2）=====。
	//                                          モデル名     重さ,倍率,高さ,判定半径,自動接続,半幅,半奥行,余白,丸型
	constexpr TreasureSettings SUGAR	   { "sugar_cube.glb" , 1, 12.f, 1.00f, .69f, 20.5f, .50f, .50f, 4.5f, false }; // 角砂糖
	constexpr TreasureSettings BISCUIT	   { "biscuit.glb"	  , 2, 25.f, .136f, .50f,  23.f, .50f, .50f, 4.5f, true };  // ビスケット
	constexpr TreasureSettings CHOCOLATE   { "chocolate.glb"  , 4, 60.f, .213f, .64f,  27.f, .36f, .56f, 4.5f, false }; // チョコレート
	constexpr TreasureSettings COOKIE      { "cookie.glb"     , 2, 23.f, .295f, .65f,  24.f, .50f, .50f, 4.5f, false }; // クッキー
	constexpr TreasureSettings MARSHMALLOW { "marshmallow.glb", 1, 12.f,  .95f, .73f,  19.f, .59f, .50f, 4.5f, false }; // マシュマロ

	// ===== お宝の調整（ステージ3）=====
	// 重さ＝運搬開始に必要なアリの数。倍率を変えるとモデル・判定球・接続位置が連動する。
	// 高さ・判定半径・半幅・半奥行は倍率を掛ける前の寸法。直撃判定球は高さの半分が中心。
	// 自動接続は中心から待機アリを拾う距離、余白は縁からアリの中心までの距離（いずれも倍率に依存しない）。
	// 丸型は楕円、角型は長方形。寿司と切り身は長辺に沿ってアリを並べる。
	//                                  モデル名       重さ, 倍率,  高さ, 判定半径, 自動接続, 半幅, 半奥行, 余白, 丸型
	constexpr TreasureSettings TUNA   { "tuna_nigiri.glb",   3, 18.f, .465f, .774f, 21.f, .746f, .299f, 4.5f, false }; // マグロ寿司
	constexpr TreasureSettings SALMON { "salmon_cut.glb",    5, 26.f, .461f, .973f, 33.f, .923f, .390f, 4.5f, false }; // サーモンの切り身
	constexpr TreasureSettings SHRIMP { "curled_shrimp.glb", 2, 15.f, .375f, 1.056f, 22.f, .855f, .621f, 4.5f, true }; // ボイルエビ
	constexpr TreasureSettings CLAM   { "hamaguri_v2.glb",   3, 23.f, .646f, .749f, 25.f, .708f, .549f, 4.5f, true }; // ハマグリ

	// 同じスポットに置く中心間隔。自動接続半径の2倍より広くすると接続範囲が重ならない。
	constexpr float SUGAR_SPACING = 42.f;
	constexpr float MARSHMALLOW_SPACING = 40.f;
	constexpr float TUNA_SPACING = 44.f; // マグロ寿司2個の中心間隔。壁までの距離にも注意。

	// 以下の必要数・サイズ・接続倍率は従来の収集物用。速度・納品距離・表示位置は共通。
	const CollectibleItemSettings COLLECTIBLE_ITEM_SETTINGS
	{
		3,		// requiredFollowerCount: 運搬開始に必要な車の台数
		1.2f,	// playerSizeMultiplier: プレイヤーに対するモデルの大きさ
		1.4f,	// attachmentRadiusMultiplier: 車を円形配置する半径
		2.5f,	// connectionRadiusMultiplier: 黄色い自動接続サークルの半径
		0.2f,	// transportSpeedMultiplier: フォロワー追従速度に掛ける通常運搬速度倍率
		1.5f,	// fullCapacitySpeedMultiplier: 最大台数接続時に通常運搬速度へ掛ける倍率
		10.0f,	// arrivalDistance: 納品完了と判定する距離
		10.0f	// labelHeightOffset: モデル上端から台数表示までの高さ
	};

	constexpr float TWO_PI = 6.28318530718f;
}

// スポットの中心座標は scene/Stage1.cpp ～ Stage3.cpp の COLLECTIBLE_START_POSITIONS で調整。
std::vector<TreasureSpawn> makeTreasureSpawns(
	int stage, const std::vector<Vector3>& spots, std::mt19937& random)
{
	std::vector<TreasureSpawn> result;
	if (stage == 1 && spots.size() == 1)
	{
		// 1スポットに角砂糖3個。正三角形の重心をスポットに合わせる。
		const float radius = SUGAR_SPACING / std::sqrt(3.f);
		for (int i = 0; i < 3; ++i)
		{
			const float angle = TWO_PI * i / 3.f;
			result.push_back({ spots.front() + Vector3(
				radius * std::sin(angle), 0.f, radius * std::cos(angle)), &SUGAR });
		}
	}
	else if ((stage == 2 || stage == 3) && spots.size() == 4)
	{
		// スポット単位で抽選し、同じ組の2個は抽選後に前後へ分ける。
		using Group = std::array<const TreasureSettings*, 4>;
		auto groups = stage == 2
			? Group{ &BISCUIT, &CHOCOLATE, &COOKIE, &MARSHMALLOW }
			: Group{ &TUNA, &SALMON, &SHRIMP, &CLAM };
		std::shuffle(groups.begin(), groups.end(), random);
		for (size_t i = 0; i < groups.size(); ++i)
		{
			if (groups[i] == &MARSHMALLOW || groups[i] == &TUNA)
			{
				const float spacing = groups[i] == &TUNA ? TUNA_SPACING : MARSHMALLOW_SPACING;
				const Vector3 offset(0.f, 0.f, spacing * .5f);
				result.push_back({ spots[i] - offset, groups[i] });
				result.push_back({ spots[i] + offset, groups[i] });
			}
			else result.push_back({ spots[i], groups[i] });
		}
	}
	else
	{
		for (const auto& spot : spots) result.push_back({ spot, nullptr });
	}
	return result;
}

const CollectibleItemSettings& CollectibleItem::getSettings()
{
	return COLLECTIBLE_ITEM_SETTINGS;
}

void CollectibleItem::init()
{
	m_state = State::WaitingForFollowers;
	m_transportDelayRemainingMicroseconds = m_initialTransportDelayMicroseconds;
	m_deliveryAbsorbRemainingMicroseconds = 0;
	m_attachedFollowerIndices.clear();
	m_srt = SRT{};
}

void CollectibleItem::update(uint64_t delta)
{
	// deltaはマイクロ秒。停止画面ではWallSceneがこの更新を呼ばない。
	m_transportDelayRemainingMicroseconds -= std::min(delta, m_transportDelayRemainingMicroseconds);
	m_deliveryAbsorbRemainingMicroseconds -= std::min(delta, m_deliveryAbsorbRemainingMicroseconds);
	// 運搬先と壁回避後の移動量が必要なため、移動更新はupdateTransportで行う。
}

void CollectibleItem::draw(uint64_t delta)
{
	// モデルと台数表示はWallSceneでまとめて描画する。
}

void CollectibleItem::dispose()
{
	m_transportDelayRemainingMicroseconds = 0;
	m_deliveryAbsorbRemainingMicroseconds = 0;
	m_attachedFollowerIndices.clear();
	m_state = State::Delivered;
}

bool CollectibleItem::tryAttachFollower(size_t followerIndex)
{
	if (!isAcceptingFollowers())
	{
		return false;
	}

	if (std::find(
		m_attachedFollowerIndices.begin(),
		m_attachedFollowerIndices.end(),
		followerIndex) != m_attachedFollowerIndices.end())
	{
		return false;
	}

	m_attachedFollowerIndices.push_back(followerIndex);
	if (m_state == State::WaitingForFollowers &&
		getAttachedFollowerCount() >= getRequiredFollowerCount())
	{
		m_state = State::Transporting;
	}

	return true;
}

bool CollectibleItem::detachFollower(size_t followerIndex)
{
	const auto found = std::find(m_attachedFollowerIndices.begin(),
		m_attachedFollowerIndices.end(), followerIndex);
	if (found == m_attachedFollowerIndices.end()) return false;
	m_attachedFollowerIndices.erase(found);
	if (!isDelivered() && getAttachedFollowerCount() < getRequiredFollowerCount())
	{
		m_state = State::WaitingForFollowers;
	}
	return true;
}

bool CollectibleItem::updateTransport(
	const Vector3& targetPosition,
	const Vector3& transportMove)
{
	if (!isTransporting())
	{
		return false;
	}

	Vector3 toTarget = targetPosition - m_srt.pos;
	toTarget.y = 0.0f;
	float distance =
		std::sqrt(toTarget.x * toTarget.x + toTarget.z * toTarget.z);

	if (distance <= COLLECTIBLE_ITEM_SETTINGS.arrivalDistance)
	{
		completeDelivery(targetPosition);
		return true;
	}

	// WallSceneで壁回避とすり抜け防止を済ませた実際の移動ベクトルを使う。
	Vector3 resolvedMove = transportMove;
	resolvedMove.y = 0.0f;
	const float moveDistance =
		std::sqrt(
			resolvedMove.x * resolvedMove.x +
			resolvedMove.z * resolvedMove.z);

	if (moveDistance > 0.0001f)
	{
		m_srt.pos.x += resolvedMove.x;
		m_srt.pos.z += resolvedMove.z;
		m_srt.rot.y = std::atan2(-resolvedMove.x, -resolvedMove.z);
	}

	toTarget = targetPosition - m_srt.pos;
	toTarget.y = 0.0f;
	distance = std::sqrt(toTarget.x * toTarget.x + toTarget.z * toTarget.z);
	if (distance <= COLLECTIBLE_ITEM_SETTINGS.arrivalDistance)
	{
		completeDelivery(targetPosition);
		return true;
	}

	return false;
}

void CollectibleItem::completeDelivery(const Vector3& targetPosition)
{
	// 納品位置は即時に確定し、吸い込みは直前の姿勢から描画だけで進める。
	m_deliveryStartPose = m_srt;
	m_deliveryAbsorbRemainingMicroseconds = DELIVERY_ABSORB_DURATION_MICROSECONDS;
	m_srt.pos.x = targetPosition.x;
	m_srt.pos.z = targetPosition.z;
	m_state = State::Delivered;
}

std::vector<size_t> CollectibleItem::cancelTransportAndReleaseFollowers()
{
	if (isDelivered() || m_attachedFollowerIndices.empty())
	{
		return {};
	}

	std::vector<size_t> releasedFollowerIndices;
	releasedFollowerIndices.swap(m_attachedFollowerIndices);
	m_state = State::WaitingForFollowers;
	return releasedFollowerIndices;
}

bool CollectibleItem::isAcceptingFollowers() const
{
	return
		!isTransportLocked() &&
		(m_state == State::WaitingForFollowers ||
			m_state == State::Transporting) &&
		getAttachedFollowerCount() < getMaximumFollowerCount();
}

bool CollectibleItem::isTransporting() const
{
	return m_state == State::Transporting;
}

bool CollectibleItem::isDelivered() const
{
	return m_state == State::Delivered;
}

bool CollectibleItem::getDrawSRT(SRT& pose) const
{
	if (!isDelivered())
	{
		pose = m_srt;
		return true;
	}
	if (m_deliveryAbsorbRemainingMicroseconds == 0) return false;

	const float progress = 1.0f - static_cast<float>(m_deliveryAbsorbRemainingMicroseconds) /
		static_cast<float>(DELIVERY_ABSORB_DURATION_MICROSECONDS);
	const float pull = progress * progress;
	pose = m_deliveryStartPose;
	pose.pos = pose.pos + (m_srt.pos - pose.pos) * pull;
	pose.scale = pose.scale * (1.0f - progress);
	return true;
}

int CollectibleItem::getAttachedFollowerCount() const
{
	return static_cast<int>(m_attachedFollowerIndices.size());
}

int CollectibleItem::getRequiredFollowerCount() const
{
	return (m_requiredFollowerCount > 0)
		? m_requiredFollowerCount
		: COLLECTIBLE_ITEM_SETTINGS.requiredFollowerCount;
}

int CollectibleItem::getMaximumFollowerCount() const
{
	return getRequiredFollowerCount() * 2;
}

bool CollectibleItem::hasMaximumFollowerCount() const
{
	return getAttachedFollowerCount() >= getMaximumFollowerCount();
}

int CollectibleItem::getAttachmentSlot(size_t followerIndex) const
{
	const auto found = std::find(
		m_attachedFollowerIndices.begin(),
		m_attachedFollowerIndices.end(),
		followerIndex);
	if (found == m_attachedFollowerIndices.end())
	{
		return -1;
	}

	return static_cast<int>(
		std::distance(m_attachedFollowerIndices.begin(), found));
}

Vector3 CollectibleItem::getAttachmentPosition(
	size_t followerIndex,
	float attachmentRadius) const
{
	const int slot = getAttachmentSlot(followerIndex);
	if (slot < 0)
	{
		return m_srt.pos;
	}

	const int slotCount = std::max(
		getAttachedFollowerCount(),
		getRequiredFollowerCount());
	const float angle =
		TWO_PI *
		(static_cast<float>(slot) / static_cast<float>(slotCount));

	if (m_treasure)
	{
		// 細長い寿司と切り身では等角度だと中央に密集するため、両側の長辺に等間隔で配置。
		// 奇数匹のときは端に1匹、偶数匹のときは両端に1匹ずつ置く。
		if (m_treasure == &TUNA || m_treasure == &SALMON)
		{
			const float width = m_treasure->halfWidth * m_srt.scale.x;
			const float depth = m_treasure->halfDepth * m_srt.scale.z;
			const float gap = m_treasure->antGap;
			const int ends = slotCount % 2 == 0 ? 2 : 1;
			float x = slot == 0 ? width + gap : -width - gap;
			float z = 0.f;
			if (slot >= ends)
			{
				const int sideIndex = slot - ends;
				const int perSide = (slotCount - ends) / 2;
				x = width * ((2.f * (sideIndex / 2) + 1.f) / perSide - 1.f);
				z = (sideIndex % 2 == 0 ? 1.f : -1.f) * (depth + gap);
			}
			const float c = std::cos(m_srt.rot.y), s = std::sin(m_srt.rot.y);
			return m_srt.pos + Vector3(x * c + z * s, 0.f, z * c - x * s);
		}

		// モデルの向きに合わせて接続点も回す。角型は最初に交差する辺まで進める。
		const float x = std::abs(std::cos(angle)) / m_treasure->halfWidth;
		const float z = std::abs(std::sin(angle)) / m_treasure->halfDepth;
		const float edge = m_srt.scale.x / (m_treasure->round
			? std::sqrt(x * x + z * z) : std::max(x, z));
		const float distance = edge + m_treasure->antGap;
		const float worldAngle = angle - m_srt.rot.y;
		return m_srt.pos + Vector3(std::cos(worldAngle) * distance,
			0.f, std::sin(worldAngle) * distance);
	}

	return
		m_srt.pos +
		Vector3(
			std::cos(angle) * attachmentRadius,
			0.0f,
			std::sin(angle) * attachmentRadius);
}
