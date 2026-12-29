#pragma once
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace ddota {
// Canonical ASCII text, fixed order, LF, no whitespace/case aliases. Last
// line contains lowercase hex of RSASSA-PKCS1-v1_5/SHA-256 signature over
// every preceding byte. Unlike two release assets this is atomic.
constexpr std::string_view kHeader = "DOTDOCK-OTA-1\n";
constexpr std::string_view kBoard = "lcdwiki_es3c35p";
constexpr size_t kSlotBytes = 0x480000;
constexpr size_t kManifestMaxBytes = 1600;
constexpr size_t kSignatureBytes = 384; // owner RSA-3072 manifest key
constexpr size_t kDigestBytes = 32;
constexpr size_t kMinImageBytes = 4096;
constexpr std::string_view kAsset = "dotdock-esp32s3.bin";
constexpr uint32_t kMaxSequence = 999999999;

struct Manifest {
    uint32_t sequence=0;
    uint32_t size=0;
    std::string version;
    std::string feed;
    std::array<unsigned char,kDigestBytes> digest{};
    std::array<unsigned char,kSignatureBytes> signature{};
    std::string signed_text;
};
inline bool dec(std::string_view s, uint32_t& n, uint32_t max) {
    if(s.empty() || s.size()>10 || s.front()<'1' || s.front()>'9') return false;
    n=0;
    for(char c:s) {
        if(c<'0' || c>'9') return false;
        if(n>(max-static_cast<uint32_t>(c-'0'))/10) return false;
        n=n*10+static_cast<uint32_t>(c-'0');
    }
    return n>0 && n<=max;
}
inline bool semver(std::string_view v) {
    // Strict numeric major.minor.patch. Sequence is independent of SemVer.
    for(int i=0;i<3;i++) {
        auto at = v.find('.');
        if((i<2 && at==std::string_view::npos)||(i==2 && at!=std::string_view::npos))return false;
        auto p=v.substr(0,at);
        if(p.empty()||p.size()>5||(p.size()>1&&p.front()=='0'))return false;
        for(char c:p)if(c<'0'||c>'9')return false;
        if(i<2)v.remove_prefix(at+1);
    }
    return true;
}
inline bool version_seq(std::string_view v, uint32_t& n) {
    if(v.size()>31 || !v.starts_with("dd"))return false;
    v.remove_prefix(2);
    auto end=v.find('-');
    return end!=std::string_view::npos && dec(v.substr(0,end),n,kMaxSequence) && semver(v.substr(end+1));
}
template<size_t N> bool hex(std::string_view s, std::array<unsigned char,N>& out) {
    if(s.size()!=2*N)return false;
    auto nibble=[](char c)->int {return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;};
    for(size_t i=0;i<N;i++){int a=nibble(s[2*i]),b=nibble(s[2*i+1]);if(a<0||b<0)return false;out[i]=static_cast<unsigned char>((a<<4)|b);}
    return true;
}
inline bool field(std::string_view& rest, std::string_view key, std::string_view& value) {
    if(!rest.starts_with(key))return false;
    rest.remove_prefix(key.size());
    const auto end=rest.find('\n');
    if(end==std::string_view::npos)return false;
    value=rest.substr(0,end);rest.remove_prefix(end+1);
    return true;
}
inline bool repo_valid(std::string_view repo);
inline bool parse_manifest(std::string_view text, Manifest& m) {
    if(text.size()>kManifestMaxBytes || !text.starts_with(kHeader))return false;
    Manifest result;
    std::string_view r=text.substr(kHeader.size()),v;
    if(!field(r,"board=",v)||v!=kBoard)return false;
    if(!field(r,"feed=",v)||!repo_valid(v))return false;
    result.feed=std::string(v);
    if(!field(r,"sequence=",v)||!dec(v,result.sequence,kMaxSequence))return false;
    uint32_t seq=0;
    if(!field(r,"version=",v)||!version_seq(v,seq)||seq!=result.sequence)return false;
    result.version=std::string(v);
    if(!field(r,"size=",v)||!dec(v,result.size,kSlotBytes)||result.size<kMinImageBytes||result.size%4096)return false;
    if(!field(r,"sha256=",v)||!hex(v,result.digest))return false;
    const auto len=text.size()-r.size();
    if(!field(r,"signature=",v)||!hex(v,result.signature)||!r.empty())return false;
    result.signed_text=std::string(text.substr(0,len));
    m=std::move(result);
    return true;
}
// Only these bounded, non-secret values are stored in encrypted OTA NVS.
// A bootstrap entry is for the already running verified app if power is
// interrupted between establishing its own metadata and marking it valid.
constexpr uint64_t boot_expectation(uint32_t sequence, unsigned network_count, bool linked, bool bootstrap) {
    return sequence==0||sequence>kMaxSequence||network_count>8?0:
        (uint64_t(sequence)<<32)|(uint32_t(network_count)<<8)|(bootstrap?2u:0u)|(linked?1u:0u);
}
inline bool pending_boot_accepts(uint64_t expected,uint32_t running,uint32_t floor,unsigned network_count,bool linked) {
    if(!expected||!running||running>kMaxSequence||network_count>8)return false;
    const auto flags=static_cast<uint32_t>(expected);
    const bool bootstrap=(flags&2)!=0;
    return (expected>>32)==running&&(flags&0xffff00fc)==0&&
        ((flags>>8)&0xff)==network_count&&((flags&1)!=0)==linked&&
        (bootstrap?running==floor:running>floor);
}
// Microsecond intervals on monotonic uptime; no persistent wall-clock
// assumptions. A dismissed release never nags again, even after restart.
inline constexpr int64_t kInitialCheckUs=60LL*1000000;
inline constexpr int64_t kPeriodicCheckUs=6LL*60*60*1000000;
inline constexpr int64_t kRetryCheckUs=30LL*60*1000000;
inline bool auto_due(bool enabled,bool idle,bool online,int64_t now,int64_t next){
    return enabled&&idle&&online&&now>=next;
}
inline bool show_banner(uint32_t offered,uint32_t dismissed){return offered>dismissed;}
inline bool newer(const Manifest& m, uint32_t running, uint32_t floor) {
    return m.sequence>running && m.sequence>floor;
}
inline bool repo_valid(std::string_view repo) {
    auto slash=repo.find('/');
    if(slash==std::string_view::npos||slash==0||slash>39||repo.size()-slash-1==0||repo.size()-slash-1>100||repo.find('/',slash+1)!=std::string_view::npos)return false;
    if(repo.substr(0,slash)=="."||repo.substr(0,slash)==".."||repo.substr(slash+1)=="."||repo.substr(slash+1)=="..")return false;
    for(char c:repo)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='/'))return false;
    return true;
}
// Only the exact provisioned feeds are accepted; strings from manifest
// or network never establish an approved destination.
inline bool feed_allowed(std::string_view feed,std::string_view primary,std::string_view fallback={}){
    return !feed.empty()&&(feed==primary||(!fallback.empty()&&feed==fallback));
}
inline bool feed_pair_valid(std::string_view primary,std::string_view fallback={}){
    return repo_valid(primary)&&(fallback.empty()||(repo_valid(fallback)&&fallback!=primary));
}
inline std::string tag(uint32_t seq){return "dotdock-ota-"+std::to_string(seq);}
inline std::string manifest_url(std::string_view repo){return "https://github.com/"+std::string(repo)+"/releases/latest/download/dotdock.manifest";}
inline std::string asset_url(std::string_view repo,uint32_t seq){return "https://github.com/"+std::string(repo)+"/releases/download/"+tag(seq)+"/"+std::string(kAsset);}
// GitHub can redirect downloads to time-limited, HTTPS-only CDN paths.
// No arbitrary host, relative redirect, credentials, ports, userinfo or '#'.
inline bool redirect_allowed(std::string_view url, std::string_view repo, bool manifest) {
    if(url.size()>4096||!url.starts_with("https://"))return false;
    for(unsigned char c:url) if(c<=32||c>=127||c=='\\'||c=='#')return false;
    url.remove_prefix(8);const auto slash=url.find('/');
    if(slash==std::string_view::npos)return false;
    auto host=url.substr(0,slash),path=url.substr(slash);
    if(host=="github.com"){
        const std::string start="/"+std::string(repo)+"/releases/download/";
        if(!path.starts_with(start))return false;
        path.remove_prefix(start.size());
        const auto sep=path.find('/');
        if(sep==std::string_view::npos)return false;
        auto t=path.substr(0,sep);constexpr std::string_view p="dotdock-ota-";
        uint32_t seq=0;
        if(!t.starts_with(p)||!dec(t.substr(p.size()),seq,kMaxSequence))return false;
        return path.substr(sep+1)==(manifest?"dotdock.manifest":kAsset);
    }
    return host=="release-assets.githubusercontent.com"||host=="objects.githubusercontent.com";
}
}
