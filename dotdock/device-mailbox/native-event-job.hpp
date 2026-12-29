#pragma once
#include "native-psa.hpp"
extern "C" {
#include "signed_exchange.h"
}
namespace ddmail {
inline constexpr std::string_view CallbackHost="connectors.api.openai.com";
struct CallbackJob {
    std::string owner,scope,box,id,nonce,path,webhookId,ts,signature,subscription;
    std::vector<uint8_t> body;
    uint64_t expires=0;
    CallbackJob()=default;
    CallbackJob(const CallbackJob&)=delete;CallbackJob& operator=(const CallbackJob&)=delete;
    CallbackJob(CallbackJob&&)=default;CallbackJob& operator=(CallbackJob&&)=default;
    ~CallbackJob(){clear();}
    void clear();
    dd_signed_request request() const;
};
bool parse_callback_job(std::string_view envelope,const Key&,std::string_view owner,std::string_view scope,std::string_view box,uint64_t now,CallbackJob&);
bool make_callback_receipt(const CallbackJob&,const Key&,unsigned status,std::string_view media,std::span<const uint8_t> body,uint64_t now,std::string&);
}
