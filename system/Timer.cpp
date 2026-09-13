#include "Timer.h"

namespace
{
	// 画面中央上の白い制限時間表示。フォロワー総数も同じ文字サイズ・余白を使う。
	constexpr TimerSettings TIMER_SETTINGS
	{
		3 * 60 * 1000,	// durationMilliseconds: 制限時間（3分 = 180000ミリ秒）
		48.0f,			// fontSize: タイマーとフォロワー総数の文字の大きさ
		24.0f,			// left: 左右の余白（タイマーは中央揃え、総数は右揃え）
		24.0f			// top: タイマーの上余白・フォロワー総数の下余白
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
	m_subMillisecondMicroseconds = 0;
	m_started = false;
}

void Timer::start()
{
	reset();
	m_started = true;
}

void Timer::updateMicroseconds(uint64_t deltaMicroseconds)
{
	if (!m_started || hasExpired()) return;
	// FPS::BeginFrameの単位はマイクロ秒。設定値のミリ秒へ変換する。
	// 1ミリ秒未満の端数を次フレームへ持ち越し、毎フレームの切り捨てを防ぐ。
	const uint64_t remainder =
		m_subMillisecondMicroseconds + deltaMicroseconds % 1000;
	const uint64_t deltaMilliseconds =
		deltaMicroseconds / 1000 + remainder / 1000;
	m_subMillisecondMicroseconds = remainder % 1000;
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
