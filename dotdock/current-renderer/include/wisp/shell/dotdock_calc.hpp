#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>
#include "wisp/base/result.hpp"
#include "wisp/base/value.hpp"
namespace wisp::shell::dotdock {
// Data-only v3 bounded calculator. No scripting, network, external state or callbacks.
class CalcModel {
public:
    Result<void> load(const Value& spec);
    void clear();
    bool active() const {return !id_.empty();}
    bool adjust(std::string_view key,int direction);
    bool can_adjust(std::string_view key,int direction) const;
    std::string formatted(std::string_view key) const;
    const Value& spec() const{return spec_;}
private:
    struct Input {int64_t lo,hi,step,initial,value;int decimals;std::string unit;};
    struct Formula {Value tokens;int decimals;std::string unit;};
    std::string id_; Value spec_;std::map<std::string,Input> inputs_;std::map<std::string,Formula> formulas_;
};
// Raw input scanner rejects duplicate object member names, including decoded escaped aliases.
bool calc_unique_json_keys(std::string_view json);
}
