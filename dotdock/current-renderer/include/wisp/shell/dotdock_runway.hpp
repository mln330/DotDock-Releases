#pragma once
#include <array>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace wisp::shell::dotdock {
// Only authenticated, observed weekly Work/Codex measurements; RAM-only and
// cleared at owner-link boundaries. Times are relative to this boot, including
// negative offsets for a still-fresh snapshot issued before boot.
class AllowanceRunway {
public:
    struct Point { int64_t observed_s=0; int percent=0; };
    enum class Estimate { Insufficient, NoMeasuredChange, BeforeReset, ThroughReset, Exhausted };
    struct Projection { Estimate state=Estimate::Insufficient; uint32_t seconds=0; };
    static constexpr uint32_t window_s=7*86400, history_s=24*3600;
    static constexpr size_t capacity=25;
    void clear(){points_={};count_=0;reset_s_=0;}
    void observe(std::string_view label,int percent,uint32_t reset_after_s,uint64_t now_ms,uint32_t age_s){
        if(label!="Work/Codex weekly"||percent<0||percent>100||reset_after_s==0||
           reset_after_s>window_s||age_s>900||age_s>=reset_after_s)return;
        const int64_t t=static_cast<int64_t>(now_ms/1000)-age_s;
        const int64_t reset=t+reset_after_s;
        // A changed reset boundary, renewed/increased balance or backwards
        // clock invalidates inference from earlier samples. Small age/clock
        // rounding jitter does not create a new week.
        if(count_&&t<=points_[count_-1].observed_s)return;
        if(count_&&(reset>reset_s_+180||reset<reset_s_-180||percent>points_[count_-1].percent))clear();
        if(count_&&t-points_[count_-1].observed_s<900)return;
        reset_s_=reset;
        while(count_&&(count_>=capacity||t-points_[0].observed_s>history_s)){
            std::move(points_.begin()+1,points_.begin()+count_,points_.begin());--count_;
        }
        points_[count_++]={t,percent};
    }
    bool matches_window(std::string_view label,uint32_t reset_after_s,uint64_t now_ms,uint32_t age_s)const{
        if(!count_||label!="Work/Codex weekly"||reset_after_s>window_s||age_s>=reset_after_s)return false;
        const auto reset=static_cast<int64_t>(now_ms/1000)-age_s+reset_after_s;
        return reset<=reset_s_+180&&reset>=reset_s_-180;
    }
    size_t size()const{return count_;}
    Point point(size_t i)const{return i<count_?points_[i]:Point{};}
    Projection projection(int current_percent,uint64_t now_ms)const{
        const int64_t now=static_cast<int64_t>(now_ms/1000);
        if(!count_||now>=reset_s_||current_percent!=points_[count_-1].percent||
           now<points_[count_-1].observed_s||now-points_[count_-1].observed_s>900)return {};
        if(current_percent==0)return {Estimate::Exhausted,0};
        if(count_<3)return {};
        const auto first=points_[0],last=points_[count_-1];
        const uint64_t elapsed=last.observed_s-first.observed_s;
        if(elapsed<4*3600)return {};
        if(first.percent==last.percent)return {Estimate::NoMeasuredChange,0};
        if(first.percent<last.percent)return {};
        // Integer rounded measurements are not exact consumption; this is a
        // simple recent pace estimate, never a guarantee or beyond one reset.
        const uint64_t seconds=(uint64_t(current_percent)*elapsed+unsigned(first.percent-last.percent)-1)/unsigned(first.percent-last.percent);
        const uint64_t until_reset=static_cast<uint64_t>(reset_s_-now);
        if(seconds>=until_reset||seconds>window_s)return {Estimate::ThroughReset,0};
        return {Estimate::BeforeReset,static_cast<uint32_t>(seconds)};
    }
private:
    std::array<Point,capacity> points_{};
    size_t count_=0;
    int64_t reset_s_=0;
};

// Idle only before the existing display-off deadline; never extend it.
constexpr uint32_t idle_card_delay_ms(int timeout_s){
    return timeout_s<=0?12000U:std::min<uint32_t>(12000U,static_cast<uint32_t>(timeout_s)*250U);
}
// Keep a legible three-card cycle for the shortest timeout; add the
// aggregate active-work card when the display remains on for longer.
constexpr unsigned idle_card_count(int timeout_s){return timeout_s>0&&timeout_s<30?3U:4U;}
// Budget a full cycle before screen-off, preserving the standby deadline.
constexpr uint32_t idle_card_period_ms(int timeout_s){
    return timeout_s<=0?8000U:std::min<uint32_t>(8000U,
        (static_cast<uint32_t>(timeout_s)*1000U-idle_card_delay_ms(timeout_s))/idle_card_count(timeout_s)-250U);
}
// Bounded listed counts are not an account-wide all-clear. Missing categories cannot
// contribute to the count.
struct QuietSignal {
    unsigned count=0;
    unsigned categories=0;
    constexpr bool available()const{return categories!=0;}
    constexpr bool complete()const{return categories==3;}
};
} // namespace wisp::shell::dotdock
