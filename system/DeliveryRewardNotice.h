#pragma once
#include <algorithm>
#include <cstdint>
#include <limits>

// 運搬報酬のHUD表示。0.5秒保持した後、1.5秒でフェードアウトする。
class DeliveryRewardNotice
{
    static constexpr uint64_t HOLD_MICROSECONDS = 500000;
    static constexpr uint64_t FADE_MICROSECONDS = 1500000;
    static constexpr uint64_t TOTAL_MICROSECONDS = HOLD_MICROSECONDS + FADE_MICROSECONDS;
    uint64_t m_followers{}, m_seconds{}, m_elapsed{};
    static uint64_t addClamped(uint64_t a, uint64_t b)
    {
        return a + std::min(b, std::numeric_limits<uint64_t>::max() - a);
    }
public:
    void reset() { m_followers = m_seconds = m_elapsed = 0; }
    void add(uint64_t followers, uint64_t seconds)
    {
        if (followers == 0 && seconds == 0) return;
        m_followers = addClamped(m_followers, followers);
        m_seconds = addClamped(m_seconds, seconds);
        m_elapsed = 0;
    }
    void updateMicroseconds(uint64_t delta)
    {
        if (m_followers == 0 && m_seconds == 0) return;
        m_elapsed += std::min(delta, TOTAL_MICROSECONDS - m_elapsed);
        if (m_elapsed == TOTAL_MICROSECONDS) reset();
    }
    uint64_t followers() const { return m_followers; }
    uint64_t seconds() const { return m_seconds; }
    float opacity() const
    {
        if (m_followers == 0 && m_seconds == 0) return 0;
        if (m_elapsed <= HOLD_MICROSECONDS) return 1;
        return static_cast<float>(TOTAL_MICROSECONDS - m_elapsed) / FADE_MICROSECONDS;
    }
};
