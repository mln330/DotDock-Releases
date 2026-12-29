#pragma once
#include "native-psa.hpp"
#include "native-site-origin.hpp"
namespace ddmail {
struct TestRead {std::string origin,box;Key reader{},status{};uint64_t utc_ms=0,last=0;unsigned sample=0;};
bool synthetic_site_post(std::string_view origin,std::string_view path,std::string_view json,uint64_t trustedUtcMs,int expected,std::size_t maxResponse,std::string& output);
bool phone_voice_reply_site_post(std::string_view origin,std::string_view json,uint64_t trustedUtcMs,std::string& output,uint64_t& elapsedMs);
bool phone_voice_site_post(std::string_view origin,std::string_view json,uint64_t trustedUtcMs,std::string& output,uint64_t& elapsedMs);
bool event_site_post(std::string_view origin,std::string_view path,std::string_view json,uint64_t trustedUtcMs,std::string& output,uint64_t& elapsedMs);
bool parse_test_read(std::string_view,TestRead&);
bool request_test_dashboard(const TestRead&,std::string& request_id);
bool read_test_dashboard(const TestRead&,std::string& output,uint64_t& sequence);
}
