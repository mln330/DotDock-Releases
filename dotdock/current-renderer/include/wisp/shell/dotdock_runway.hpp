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

// Entry delay is independent of standby. Never shorten it to fit screen-off.
inline constexpr std::array<int,6> idle_delays_s{120,180,300,600,900,1800};
constexpr bool valid_idle_delay(int s){
    for(int choice:idle_delays_s)if(s==choice)return true;
    return false;
}
constexpr uint32_t idle_card_delay_ms(int delay_s){
    return uint32_t(valid_idle_delay(delay_s)?delay_s:120)*1000U;
}
constexpr uint32_t idle_card_period_ms=8000U;
constexpr uint32_t idle_card_min_ms=5000U;
constexpr uint32_t idle_remaining_ms(int timeout_s,uint32_t inactivity_ms){
    if(timeout_s<=0)return UINT32_MAX;
    const auto deadline=uint32_t(timeout_s)*1000U;
    return inactivity_ms>=deadline?0:deadline-inactivity_ms;
}
constexpr bool idle_can_start(int delay_s,int timeout_s,uint32_t inactivity_ms){
    return inactivity_ms>=idle_card_delay_ms(delay_s)&&idle_remaining_ms(timeout_s,inactivity_ms)>=idle_card_min_ms;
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
