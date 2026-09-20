#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// 値はStage1.cpp / Stage2.cpp / Stage3.cppで個別に指定する。
struct FloorIntroSettings
{
    float fadeInSeconds{0.6f};
    float holdSeconds{1.0f};
    float fadeOutSeconds{0.6f};
    float fontSize{72.0f};
    float backgroundOpacity{0.35f};
};

// 描画から独立した開始演出。ゲームと同じマイクロ秒単位で更新する。
class FloorIntro
{
    FloorIntroSettings m_settings{};
    uint64_t m_elapsed{}, m_fadeIn{}, m_hold{}, m_fadeOut{};
    bool m_active{};
    static uint64_t duration(float seconds)
    {
        if (!std::isfinite(seconds)) return 0;
        return static_cast<uint64_t>(std::llround(std::clamp(seconds,0.0f,3600.0f)*1000000.0));
    }
public:
    void reset() { m_elapsed=0; m_active=false; }
    void start(FloorIntroSettings settings)
    {
        m_settings=settings;
        m_settings.fontSize=std::isfinite(settings.fontSize) ? std::max(settings.fontSize,1.0f) : 72.0f;
        m_settings.backgroundOpacity=std::isfinite(settings.backgroundOpacity)
            ? std::clamp(settings.backgroundOpacity,0.0f,1.0f) : 0.35f;
        m_fadeIn=duration(settings.fadeInSeconds);
        m_hold=duration(settings.holdSeconds);
        m_fadeOut=duration(settings.fadeOutSeconds);
        m_elapsed=0;
        m_active=m_fadeIn+m_hold+m_fadeOut>0;
    }
    void updateMicroseconds(uint64_t delta)
    {
        if (!m_active) return;
        const uint64_t total=m_fadeIn+m_hold+m_fadeOut;
        m_elapsed+=std::min(delta,total-m_elapsed);
        m_active=m_elapsed<total;
    }
    bool isActive() const { return m_active; }
    const FloorIntroSettings& getSettings() const { return m_settings; }
    float opacity() const
    {
        if (!m_active) return 0;
        if (m_elapsed<m_fadeIn) return static_cast<float>(static_cast<double>(m_elapsed)/m_fadeIn);
        if (m_elapsed<m_fadeIn+m_hold) return 1;
        return m_fadeOut>0 ? static_cast<float>(static_cast<double>(m_fadeIn+m_hold+m_fadeOut-m_elapsed)/m_fadeOut) : 0;
    }
};
