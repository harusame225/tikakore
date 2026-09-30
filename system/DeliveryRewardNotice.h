#pragma once
#include <algorithm>
#include <cstdint>
#include <limits>

// 運搬報酬・フォロワー減少のHUD表示。0.5秒保持し、1.5秒でフェードアウトする。
class DeliveryRewardNotice
{
    static constexpr uint64_t HOLD_MICROSECONDS = 500000;
    static constexpr uint64_t FADE_MICROSECONDS = 1500000;
    static constexpr uint64_t TOTAL_MICROSECONDS = HOLD_MICROSECONDS + FADE_MICROSECONDS;
    struct Notice
    {
        uint64_t count{}, elapsed{};
        void add(uint64_t amount)
        {
            if (amount == 0) return;
            count += std::min(amount, std::numeric_limits<uint64_t>::max() - count);
            elapsed = 0;
        }
        void update(uint64_t delta)
        {
            if (count == 0) return;
            elapsed += std::min(delta, TOTAL_MICROSECONDS - elapsed);
            if (elapsed == TOTAL_MICROSECONDS) *this = {};
        }
        float opacity() const
        {
            if (count == 0) return 0;
            if (elapsed <= HOLD_MICROSECONDS) return 1;
            return static_cast<float>(TOTAL_MICROSECONDS - elapsed) / FADE_MICROSECONDS;
        }
    };
    Notice m_followers, m_seconds;
    bool m_followerLoss{};
public:
    void reset() { m_followers = {}; m_seconds = {}; m_followerLoss = false; }
    void add(uint64_t followers, uint64_t seconds)
    {
        if (followers > 0)
        {
            // 増減を相殺せず、最後に起きた種類の通知へ切り替える。
            if (m_followerLoss) m_followers = {};
            m_followerLoss = false;
            m_followers.add(followers);
        }
        m_seconds.add(seconds);
    }
    void loseFollowers(uint64_t count)
    {
        if (count == 0) return;
        if (!m_followerLoss) m_followers = {};
        m_followerLoss = true;
        m_followers.add(count);
    }
    void updateMicroseconds(uint64_t delta)
    {
        // 減少通知でタイマーの増加表示が延長・再表示されないよう、別々に進める。
        m_followers.update(delta);
        m_seconds.update(delta);
    }
    uint64_t followers() const { return m_followers.count; }
    uint64_t seconds() const { return m_seconds.count; }
    bool isFollowerLoss() const { return m_followerLoss; }
    float followerOpacity() const { return m_followers.opacity(); }
    float secondsOpacity() const { return m_seconds.opacity(); }
    float opacity() const { return std::max(followerOpacity(), secondsOpacity()); }
};
