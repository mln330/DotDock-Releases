#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
namespace wisp::shell::dotdock {
// A single explicitly named usage window. No universal ChatGPT quota is implied.
// All values must come from a verified source or a clearly labeled synthetic fixture.
class UsageGlance {
public:
    enum class State {Unavailable,Fresh,Stale};
    static constexpr uint32_t fresh_for_seconds=900;
    bool set(std::string label,int percent,uint32_t reset_after_seconds,uint64_t received_ms,uint32_t age_at_receipt_seconds=0){
        clear();
        if(label.empty()||label.size()>22||(label!="Work/Codex weekly"&&!std::all_of(label.begin(),label.end(),[](unsigned char c){return(c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c==' '||c=='-';}))||percent<0||percent>100||reset_after_seconds==0||reset_after_seconds>31U*86400U||age_at_receipt_seconds>31U*86400U)return false;
        label_=std::move(label);percent_=percent;reset_=reset_after_seconds;received_ms_=received_ms;age_=age_at_receipt_seconds;available_=true;return true;
    }
    void clear(){label_.clear();percent_=0;reset_=age_=0;received_ms_=0;available_=false;}
    State state(uint64_t now_ms) const {if(!available_)return State::Unavailable;auto age=age_seconds(now_ms);return age>fresh_for_seconds||age>=reset_?State::Stale:State::Fresh;}
    const std::string& label()const{return label_;}
    int percent()const{return percent_;}
    uint64_t observed_age_seconds(uint64_t now_ms)const{return age_seconds(now_ms);}
    bool reset_elapsed(uint64_t now_ms)const{return available_&&age_seconds(now_ms)>=reset_;}
    uint32_t reset_after_seconds()const{return reset_;}
    uint32_t remaining_reset_seconds(uint64_t now_ms)const{
        return available_&&!reset_elapsed(now_ms)?static_cast<uint32_t>(uint64_t(reset_)-age_seconds(now_ms)):0;
    }
    // Reset countdown is only current when the measurement is fresh.
    std::string reset_label(uint64_t now_ms)const {
        if(state(now_ms)!=State::Fresh)return "Refresh needed";
        auto remaining=uint64_t(reset_)-age_seconds(now_ms);auto minutes=(remaining+59)/60;
        if(minutes>=1440)return std::to_string(minutes/1440)+"d "+std::to_string((minutes%1440)/60)+"h";
        if(minutes>=60)return std::to_string(minutes/60)+"h "+std::to_string(minutes%60)+"m";
        return std::to_string(minutes)+"m";
    }
    std::string render_key(uint64_t now_ms)const{return label_+":"+std::to_string(int(state(now_ms)))+":"+std::to_string(percent_)+":"+reset_label(now_ms);}
private:
    uint64_t age_seconds(uint64_t now_ms)const {if(now_ms<received_ms_)return uint64_t(fresh_for_seconds)+1;return uint64_t(age_)+(now_ms-received_ms_)/1000;}
    std::string label_;int percent_=0;uint32_t reset_=0,age_=0;uint64_t received_ms_=0;bool available_=false;
};
}
