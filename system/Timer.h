#pragma once

#include <cstdint>
#include <string>

// 時間・HUDの文字サイズ・余白・増加テキストの位置は Timer.cpp で調整する。
struct TimerSettings
{
	uint64_t durationMilliseconds;
	float fontSize;
	float left;
	float top;
	uint64_t deliveryBonusSeconds;
	float timerRewardOffsetX;
	float timerRewardOffsetY;
	float followerRewardOffsetX;
	float followerRewardOffsetY;
};

// 描画には依存しないカウントダウン。ゲーム更新と同じマイクロ秒を受け取る。
class Timer
{
public:
	static const TimerSettings& getSettings();
	explicit Timer(uint64_t durationMilliseconds = getSettings().durationMilliseconds);
	void reset();
	void start();
	void updateMicroseconds(uint64_t deltaMicroseconds);
	void addSeconds(uint64_t seconds);
	bool hasExpired() const;
	uint64_t getRemainingMilliseconds() const;
	std::string getDisplayText() const;

private:
	uint64_t m_durationMilliseconds;
	uint64_t m_remainingMilliseconds;
	uint64_t m_subMillisecondMicroseconds{ 0 };
	bool m_started{ false };
};
