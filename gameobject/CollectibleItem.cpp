#include "CollectibleItem.h"

#include <algorithm>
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
	//                                  モデル名          重さ, 倍率,  高さ, 判定半径, 自動接続, 半幅, 半奥行, 余白, 丸型
	constexpr TreasureSettings TUNA   { "tuna_nigiri.glb",   3, 18.f, .465f,  .774f, 21.f, .746f, .299f, 4.5f, false }; // マグロ寿司
	constexpr TreasureSettings SALMON { "salmon_cut.glb",    5, 40.f, .461f,  .973f, 33.f, .923f, .390f, 4.5f, false }; // サーモンの切り身
	constexpr TreasureSettings SHRIMP { "curled_shrimp.glb", 2, 20.f, .375f, 1.056f, 22.f, .855f, .621f, 4.5f, true }; // ボイルエビ
	constexpr TreasureSettings CLAM   { "hamaguri_v2.glb",   3, 23.f, .646f,  .749f, 25.f, .708f, .549f, 4.5f, true }; // ハマグリ

	// ===== お宝の調整（ステージ4）=====
	//                                    モデル名          重さ, 倍率, 高さ, 判定半径, 自動接続, 半幅, 半奥行, 余白, 丸型
	constexpr TreasureSettings CARROT { "carrot.glb",         5, 22.f, .508f, 1.052f, 30.f, 1.038f, .320f, 4.5f, false }; // 人参
	constexpr TreasureSettings DAIKON { "daikon.glb",        10, 30.f, .626f, 1.228f, 39.f, 1.225f, .446f, 4.5f, false }; // 大根
	constexpr TreasureSettings TOMATO { "cherry_tomato.glb",  2, 15.f, 1.063f, .512f, 17.f, .500f, .499f, 4.5f, true }; // プチトマト
	constexpr TreasureSettings PEPPER { "green_pepper.glb",   3, 24.f, 1.571f, .541f, 23.f, .496f, .494f, 4.5f, true }; // ピーマン
	constexpr TreasureSettings CORN   { "corn_slice.glb",     3, 26.f, .654f,  .521f, 24.f, .511f, .511f, 4.5f, true }; // トウモロコシの輪切り

	// ===== お宝の調整（ステージ5・6）=====
	// ステージ5                           モデル名             重さ, 倍率, 高さ, 判定半径, 自動接続, 半幅, 半奥行, 余白, 丸型
	constexpr TreasureSettings STEAK   { "steak.glb",           5, 32.f, .291f,  .994f, 39.f,  .946f, .572f, 4.5f, true  }; // ステーキ
	constexpr TreasureSettings NEGIMA  { "negima.glb",          3, 19.f, .460f, 1.524f, 36.f, 1.522f, .307f, 4.5f, false }; // 焼き鳥
	constexpr TreasureSettings WIENER  { "octopus_wiener.glb",  2, 18.f, 1.005f, .830f, 22.f, .716f, .741f, 4.5f, true  }; // ウインナー
	constexpr TreasureSettings BACON   { "bacon.glb",           3, 22.f, .249f, 1.128f, 31.f, 1.035f, .446f, 4.5f, false }; // ベーコン
	constexpr TreasureSettings CHICKEN { "fried_chicken.glb",   4, 25.f, .983f, 1.013f, 32.f,  .993f, .477f, 4.5f, true  }; // フライドチキン
	constexpr TreasureSettings HAMBURG { "hamburg.glb",         5, 34.f, .516f,  .766f, 33.f,  .756f, .608f, 4.5f, true  }; // ハンバーグ

	// ステージ6                           モデル名       重さ, 倍率, 高さ, 判定半径, 自動接続, 半幅, 半奥行, 余白, 丸型
	constexpr TreasureSettings APPLE      { "apple.glb",       5, 43.f, 1.055f, .537f, 30.f, .518f, .516f, 4.5f, true }; // リンゴ
	constexpr TreasureSettings STRAWBERRY { "strawberry.glb",  2, 24.f,  .918f, .536f, 20.f, .499f, .432f, 4.5f, true }; // イチゴ
	constexpr TreasureSettings BANANA     { "banana.glb",      4, 23.f,  .838f, 1.159f, 33.f, 1.002f, .649f, 4.5f, true }; // バナナ
	constexpr TreasureSettings WATERMELON { "watermelon.glb", 20, 78.f, 1.218f, .508f, 46.f, .508f, .508f, 4.5f, true }; // スイカ
	constexpr TreasureSettings GRAPES     { "grapes.glb",      5, 28.f, 1.059f, .885f, 32.f, .883f, .497f, 4.5f, true }; // ブドウ
	constexpr TreasureSettings PEACH      { "peach.glb",       4, 37.f,  .943f, .535f, 27.f, .516f, .488f, 4.5f, true }; // モモ
	constexpr TreasureSettings CHERRIES   { "cherries.glb",    1, 15.f, 1.551f, .647f, 17.f, .646f, .326f, 4.5f, true }; // サクランボ

	// 同じスポットに置く中心間隔。自動接続半径の2倍より広くすると接続範囲が重ならない。
	constexpr float SUGAR_SPACING = 42.f;
	constexpr float MARSHMALLOW_SPACING = 40.f;
	constexpr float TOMATO_SPACING = 36.f; // プチトマトの左右の間隔。高台の幅にも注意。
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

// スポットの中心座標は scene/Stage1.cpp ～ Stage3.cpp、Stage5.cpp、Stage6.cpp の COLLECTIBLE_START_POSITIONS、
// ステージ4は scene/Stage4.cpp の m_settings.collectibles で調整。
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
	else if (((stage == 2 || stage == 3) && spots.size() == 4) ||
		(stage >= 4 && stage <= 6 && spots.size() == static_cast<size_t>(stage + 1)))
	{
		// 種類ごとに抽選し、同じ組の2個は抽選後に分ける。高台の高さは両方に引き継ぐ。
		std::vector<const TreasureSettings*> groups;
		if (stage == 2) groups = { &BISCUIT, &CHOCOLATE, &COOKIE, &MARSHMALLOW };
		if (stage == 3) groups = { &TUNA, &SALMON, &SHRIMP, &CLAM };
		if (stage == 4) groups = { &CARROT, &DAIKON, &TOMATO, &PEPPER, &CORN };
		if (stage == 5) groups = { &STEAK, &NEGIMA, &WIENER, &BACON, &CHICKEN, &HAMBURG };
		if (stage == 6) groups = { &APPLE, &STRAWBERRY, &BANANA, &WATERMELON, &GRAPES, &PEACH, &CHERRIES };
		std::shuffle(groups.begin(), groups.end(), random);
		for (size_t i = 0; i < groups.size(); ++i)
		{
			const auto* item = groups[i];
			if (item == &MARSHMALLOW || item == &TUNA || item == &TOMATO)
			{
				const Vector3 offset = item == &TOMATO
					? Vector3(TOMATO_SPACING * .5f, 0.f, 0.f)
					: Vector3(0.f, 0.f, (item == &TUNA ? TUNA_SPACING : MARSHMALLOW_SPACING) * .5f);
				result.push_back({ spots[i] - offset, item });
				result.push_back({ spots[i] + offset, item });
			}
			else result.push_back({ spots[i], item });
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

namespace
{
	// 倍率78のスイカでは、31等分すると隣のアリと当たり判定が重なる。
	constexpr int WATERMELON_INNER_CAPACITY = 30;
}

float CollectibleItem::getOuterRingOffset() const
{
	// 外周を使う間だけアリ1匹分の幅を経路探索にも加える。
	return m_treasure == &WATERMELON && getAttachedFollowerCount() > WATERMELON_INNER_CAPACITY
		? 2.f * WATERMELON.antGap : 0.f;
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
	const float offset = getOuterRingOffset();
	const bool outer = offset > 0.f && slot >= WATERMELON_INNER_CAPACITY;
	// 内周の30匹は動かさず、追加分だけを外周に等間隔で配置する。
	const int ringCount = outer ? slotCount - WATERMELON_INNER_CAPACITY
		: (offset > 0.f ? WATERMELON_INNER_CAPACITY : slotCount);
	const int ringSlot = outer ? slot - WATERMELON_INNER_CAPACITY : slot;
	const float angle = TWO_PI * (static_cast<float>(ringSlot) / static_cast<float>(ringCount));

	if (m_treasure)
	{
		// 細長いお宝では等角度だと中央に密集するため、両側の長辺に等間隔で配置。
		// 大根は長辺を片側7匹までとし、残りを両端に分散する。
		if (m_treasure == &TUNA || m_treasure == &SALMON ||
			m_treasure == &CARROT || m_treasure == &DAIKON ||
			m_treasure == &NEGIMA || m_treasure == &BACON)
		{
			const float width = m_treasure->halfWidth * m_srt.scale.x;
			const float depth = m_treasure->halfDepth * m_srt.scale.z;
			const float gap = m_treasure->antGap;
			const int minimumEnds = slotCount % 2 == 0 ? 2 : 1;
			const int ends = m_treasure == &DAIKON ? std::max(minimumEnds, slotCount - 14) : minimumEnds;
			float x = slot == 0 ? width + gap : -width - gap;
			float z = 0.f;
			if (slot < ends && ends > 2)
			{
				const int count = (ends + 1 - slot % 2) / 2;
				x = slot % 2 == 0 ? width + gap : -width - gap;
				const int row = slot / 2;
				if (count == 2) z = (row == 0 ? 1.f : -1.f) * depth * .5f;
				if (count == 3 && row > 0) z = (row == 1 ? 1.f : -1.f) * depth * .82f;
			}
			else if (slot >= ends)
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
		const float distance = edge + m_treasure->antGap + (outer ? offset : 0.f);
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
