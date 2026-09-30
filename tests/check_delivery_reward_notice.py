"""Check reward fading and the production HUD layout with a recording text renderer."""
from pathlib import Path
import subprocess
import tempfile
from enemy_test_support import block
root=Path(__file__).resolve().parent.parent
scene=(root/'scene/WallScene.cpp').read_text(encoding='utf-8-sig')
source=r'''
#include <cassert>
#include <cmath>
#include <memory>
#include <string>
#include <iostream>
#include "DeliveryRewardNotice.h"
struct D2D1_RECT_F {float left,top,right,bottom;};
struct DWRITE_TEXT_METRICS {float left{},top{},width{},height{};};
namespace D2D1 {D2D1_RECT_F RectF(float l,float t,float r,float b){return {l,t,r,b};}}
bool SUCCEEDED(int hr){return hr>=0;}
#include "Timer.h"
TimerSettings testSettings{300000,48,24,24,10,0,0,0,0};
const TimerSettings& Timer::getSettings(){return testSettings;}
Timer::Timer(uint64_t){}
std::string Timer::getDisplayText()const{return "05:10";}
struct Application {
    inline static float width{1280},height{720};
    static float GetWidth(){return width;}static float GetHeight(){return height;}
};
struct DirectWrite {
    bool bottomRight{};int calls{};float alpha{};std::string text;D2D1_RECT_F rect{};
    int MeasureString(const std::string&,float w,float h,DWRITE_TEXT_METRICS& m) {
        m.width=120;m.height=60;m.left=bottomRight?w-m.width:(w-m.width)*.5f;
        m.top=bottomRight?h-m.height:0;return 0;
    }
    void DrawStringFaded(const std::string& t,D2D1_RECT_F r,float a){++calls;text=t;rect=r;alpha=a;}
};
struct WallScene {
    DeliveryRewardNotice m_deliveryRewardNotice;Timer m_gameTimer;
    std::unique_ptr<DirectWrite> m_timerTextRenderer=std::make_unique<DirectWrite>();
    std::unique_ptr<DirectWrite> m_timerRewardTextRenderer=std::make_unique<DirectWrite>();
    std::unique_ptr<DirectWrite> m_followerCountTextRenderer=std::make_unique<DirectWrite>();
    std::unique_ptr<DirectWrite> m_followerRewardTextRenderer=std::make_unique<DirectWrite>();
    size_t getLivingFollowerCount()const{return 23;}
    void drawDeliveryRewards();
};
DRAW_METHOD
int main() {
    DeliveryRewardNotice notice;
    assert(notice.opacity()==0);
    notice.add(3,10);assert(notice.followers()==3 && notice.seconds()==10 && notice.opacity()==1);
    notice.updateMicroseconds(500000);assert(notice.opacity()==1);
    notice.updateMicroseconds(750000);assert(notice.opacity()==.5f);
    notice.add(2,10);assert(notice.followers()==5 && notice.seconds()==20 && notice.opacity()==1);
    notice.updateMicroseconds(2000000);assert(notice.opacity()==0 && notice.followers()==0 && notice.seconds()==0);
    notice.add(0,0);assert(notice.opacity()==0);
    notice.add(1,0);notice.updateMicroseconds(UINT64_MAX);assert(notice.opacity()==0);
    notice.add(0,10);notice.reset();assert(notice.opacity()==0);
    // Gains and losses replace each other; repeated losses accumulate without resetting the timer notice.
    notice.add(3,10);notice.updateMicroseconds(1250000);
    notice.loseFollowers(1);
    assert(notice.isFollowerLoss() && notice.followers()==1 && notice.followerOpacity()==1);
    assert(notice.seconds()==10 && notice.secondsOpacity()==.5f);
    notice.loseFollowers(2);assert(notice.followers()==3 && notice.secondsOpacity()==.5f);
    notice.updateMicroseconds(750000);
    assert(notice.seconds()==0 && notice.secondsOpacity()==0 && notice.followerOpacity()>0);
    notice.loseFollowers(0);assert(notice.followers()==3 && notice.followerOpacity()<1);
    notice.add(2,0);assert(!notice.isFollowerLoss() && notice.followers()==2 && notice.seconds()==0);
    notice.loseFollowers(1);notice.updateMicroseconds(1250000);assert(notice.followerOpacity()==.5f);
    notice.add(0,10);assert(notice.followerOpacity()==.5f && notice.secondsOpacity()==1);
    notice.updateMicroseconds(750000);assert(notice.followers()==0 && notice.seconds()>0);
    notice.loseFollowers(1);assert(notice.followers()==1); // Expired loss never accumulates again.
    notice.loseFollowers(UINT64_MAX);notice.loseFollowers(1);assert(notice.followers()==UINT64_MAX);
    notice.updateMicroseconds(UINT64_MAX);assert(notice.opacity()==0);
    notice.loseFollowers(2);notice.reset();assert(notice.opacity()==0 && !notice.isFollowerLoss());
    for(float width:{640,1280,1920}) {
        Application::width=width;Application::height=width*9/16;
        WallScene s;s.m_followerCountTextRenderer->bottomRight=true;
        s.drawDeliveryRewards();assert(s.m_timerRewardTextRenderer->calls==0);
        s.m_deliveryRewardNotice.add(3,10);s.drawDeliveryRewards();
        auto& timer=*s.m_timerRewardTextRenderer;auto& cars=*s.m_followerRewardTextRenderer;
        assert(timer.text=="+10" && cars.text=="+3");
        assert(timer.rect.left==width*.5f+60+12 && timer.rect.top==24);
        assert(cars.rect.right==width-24 && cars.rect.bottom==Application::height-24-60-12);
        assert(timer.alpha==1 && cars.alpha==1);
        s.m_deliveryRewardNotice.updateMicroseconds(1250000);s.drawDeliveryRewards();
        assert(timer.alpha==.5f && cars.alpha==.5f);
        s.m_deliveryRewardNotice.updateMicroseconds(750000);s.drawDeliveryRewards();
        assert(timer.calls==2 && cars.calls==2);
        s.m_deliveryRewardNotice.add(2,0);s.drawDeliveryRewards();
        assert(timer.calls==2 && cars.calls==3 && cars.text=="+2");
        const auto positiveRect=cars.rect;
        s.m_deliveryRewardNotice.loseFollowers(1);s.drawDeliveryRewards();
        assert(cars.text=="-1" && cars.alpha==1 && timer.calls==2);
        assert(cars.rect.left==positiveRect.left && cars.rect.right==positiveRect.right);
        assert(cars.rect.top==positiveRect.top && cars.rect.bottom==positiveRect.bottom);
        s.m_deliveryRewardNotice.loseFollowers(2);s.drawDeliveryRewards();assert(cars.text=="-3");
        s.m_deliveryRewardNotice.updateMicroseconds(1250000);s.drawDeliveryRewards();assert(cars.alpha==.5f);
        const auto calls=cars.calls;
        s.m_deliveryRewardNotice.updateMicroseconds(750000);s.drawDeliveryRewards();assert(cars.calls==calls);

    }
    // Independent X/Y offsets translate the whole layout without resizing it.
    for(float direction:{-1.0f,1.0f}) {
        WallScene s;s.m_followerCountTextRenderer->bottomRight=true;
        s.m_deliveryRewardNotice.add(3,10);s.drawDeliveryRewards();
        const auto timerBase=s.m_timerRewardTextRenderer->rect;
        const auto carsBase=s.m_followerRewardTextRenderer->rect;
        testSettings.timerRewardOffsetX=30*direction;testSettings.timerRewardOffsetY=-20*direction;
        testSettings.followerRewardOffsetX=-40*direction;testSettings.followerRewardOffsetY=15*direction;
        s.drawDeliveryRewards();
        const auto timer=s.m_timerRewardTextRenderer->rect,cars=s.m_followerRewardTextRenderer->rect;
        assert(timer.left==timerBase.left+30*direction && timer.right==timerBase.right+30*direction);
        assert(timer.top==timerBase.top-20*direction && timer.bottom==timerBase.bottom-20*direction);
        assert(cars.left==carsBase.left-40*direction && cars.right==carsBase.right-40*direction);
        assert(cars.top==carsBase.top+15*direction && cars.bottom==carsBase.bottom+15*direction);
        s.m_deliveryRewardNotice.loseFollowers(4);s.drawDeliveryRewards();
        const auto loss=s.m_followerRewardTextRenderer->rect;
        assert(s.m_followerRewardTextRenderer->text=="-4");
        assert(loss.left==cars.left && loss.right==cars.right && loss.top==cars.top && loss.bottom==cars.bottom);
        testSettings.timerRewardOffsetX=testSettings.timerRewardOffsetY=0;
        testSettings.followerRewardOffsetX=testSettings.followerRewardOffsetY=0;
    }
    std::cout<<"Follower gains/losses: signs, accumulation, independent timer fade, expiry/reset and identical HUD positions passed.\n";
}
'''.replace('DRAW_METHOD',block(scene,'void WallScene::drawDeliveryRewards()'))
with tempfile.TemporaryDirectory(prefix='reward-notice-') as temp:
    path=Path(temp);(path/'check.cpp').write_text(source)
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-I',str(root/'system'),str(path/'check.cpp'),'-o',str(path/'check')],check=True)
    subprocess.run([str(path/'check')],check=True)
