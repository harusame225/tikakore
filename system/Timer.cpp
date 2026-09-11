#include "Timer.h"

namespace
{
	// 画面左上の白い制限時間表示。文字サイズは fontSize を変更する。
	constexpr TimerSettings TIMER_SETTINGS
	{
		3 * 60 * 1000,	// durationMilliseconds: 制限時間（3分 = 180000ミリ秒）
		48.0f,			// fontSize: 白いタイマー文字の大きさ
		24.0f,			// left: 画面左端からの位置
		24.0f			// top: 画面上端からの位置
	};
}

const TimerSettings& Timer::getSettings()
{
	return TIMER_SETTINGS;
}

Timer::Timer(uint64_t durationMilliseconds)
	: m_durationMilliseconds(durationMilliseconds),
	  m_remainingMilliseconds(durationMilliseconds)
{
}

void Timer::reset()
{
	m_remainingMilliseconds = m_durationMilliseconds;
	m_started = false;
}

void Timer::start()
{
	reset();
	m_started = true;
}

void Timer::update(uint64_t deltaMilliseconds)
{
	if (!m_started) return;
	// 大きなdeltaでも0で止め、符号なし整数の巻き戻りを防ぐ。
	m_remainingMilliseconds = deltaMilliseconds >= m_remainingMilliseconds
		? 0 : m_remainingMilliseconds - deltaMilliseconds;
}

bool Timer::hasExpired() const
{
	return m_started && m_remainingMilliseconds == 0;
}

uint64_t Timer::getRemainingMilliseconds() const
{
	return m_remainingMilliseconds;
}

std::string Timer::getDisplayText() const
{
	// 1秒未満が残っている間は00:01。実際の時間切れと00:00を一致させる。
	const uint64_t seconds = m_remainingMilliseconds / 1000 +
		(m_remainingMilliseconds % 1000 != 0 ? 1 : 0);
	const uint64_t minutes = seconds / 60;
	const uint64_t remainder = seconds % 60;
	return (minutes < 10 ? "0" : "") + std::to_string(minutes) + ":" +
		(remainder < 10 ? "0" : "") + std::to_string(remainder);
}
