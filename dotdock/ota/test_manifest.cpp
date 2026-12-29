#include "ota_manifest.hpp"
#include <cassert>
#include <iostream>
#include <string>
using namespace ddota;
int main(){
    const std::string body="DOTDOCK-OTA-1\nboard=lcdwiki_es3c35p\nfeed=example/DotDock-Releases\nsequence=12\nversion=dd12-1.0.1\nsize=4132864\nsha256="+std::string(64,'a')+"\n";
    const std::string wire=body+"signature="+std::string(768,'b')+"\n";
    Manifest m;
    assert(parse_manifest(wire,m));assert(m.sequence==12&&m.feed=="example/DotDock-Releases");assert(m.size==4132864&&m.version=="dd12-1.0.1"&&m.signed_text==body);
    assert(m.digest[0]==0xaa&&m.signature[383]==0xbb);
    // Candidate has to be the exact expected sequence and recover local
    // link/saved-network count. Initial same-slot metadata interruption
    // uses a separate bootstrap marker and exactly the current floor.
    const auto candidate=boot_expectation(12,2,true,false);
    const auto bootstrap=boot_expectation(11,2,true,true);
    assert(pending_boot_accepts(candidate,12,11,2,true));
    assert(!pending_boot_accepts(candidate,12,12,2,true));
    assert(!pending_boot_accepts(candidate,11,10,2,true));
    assert(!pending_boot_accepts(candidate,12,11,0,true));
    assert(!pending_boot_accepts(candidate,12,11,2,false));
    assert(!pending_boot_accepts(candidate|4,12,11,2,true));
    assert(!pending_boot_accepts(0,12,11,2,true));
    assert(pending_boot_accepts(bootstrap,11,11,2,true));
    assert(!pending_boot_accepts(bootstrap,11,10,2,true));
    assert(!pending_boot_accepts(bootstrap,11,11,2,false));
    assert(!boot_expectation(11,9,true,true));
    assert(newer(m,11,10));assert(!newer(m,12,10));assert(!newer(m,10,12));assert(!newer(m,11,13));
    assert(!auto_due(true,true,true,kInitialCheckUs-1,kInitialCheckUs));
    assert(auto_due(true,true,true,kInitialCheckUs,kInitialCheckUs));
    assert(!auto_due(false,true,true,kInitialCheckUs,kInitialCheckUs));
    assert(!auto_due(true,false,true,kInitialCheckUs,kInitialCheckUs));
    assert(!auto_due(true,true,false,kInitialCheckUs,kInitialCheckUs));
    assert(kPeriodicCheckUs==21600000000LL&&kRetryCheckUs==1800000000LL);
    assert(show_banner(12,11)&&!show_banner(12,12)&&!show_banner(12,13));
    assert(!show_banner(0,0)&&show_banner(13,12));
    auto rejected=[&](std::string s){Manifest bad;assert(!parse_manifest(s,bad));};
    rejected(wire+"\n");rejected(wire.substr(0,wire.size()-1));rejected(wire+"extra=bad\n");
    auto alter=[&](std::string from,std::string to){auto copy=wire;auto off=copy.find(from);assert(off!=copy.npos);copy.replace(off,from.size(),to);rejected(copy);};
    alter("board=lcdwiki_es3c35p","board=wrong");
    alter("feed=example/DotDock-Releases","feed=../..");
    alter("sequence=12","sequence=012");alter("sequence=12","sequence=13");alter("sequence=12","sequence=4294967297");
    alter("version=dd12-1.0.1","version=dd12-1.0.01");alter("version=dd12-1.0.1","version=dd12-1.0.1-dirty");
    alter("size=4132864","size=4718593");alter("size=4132864","size=1");
    alter("sha256=a","sha256=A");alter("signature=b","signature=x");alter("board=","board=\r");
    alter("version=dd12","version=dd1");alter("sequence=12","sequence=+12");
    assert(repo_valid("example/DotDock-Releases"));assert(!repo_valid("https://github.com/example/repo"));assert(!repo_valid("example/../x"));assert(!repo_valid("example/.."));
    const std::string repo="example/DotDock-Releases";
    const std::string primary="example-owner/DotDock",backup="example-owner/DotDock-Releases";
    assert(feed_pair_valid(primary,backup)&&feed_pair_valid(primary));
    assert(!feed_pair_valid(primary,primary)&&!feed_pair_valid("",backup)&&!feed_pair_valid(primary,"https://evil.test/"));
    assert(feed_allowed(primary,primary,backup)&&feed_allowed(backup,primary,backup));
    assert(!feed_allowed("",primary,backup)&&!feed_allowed("example-owner/dotdock",primary,backup));
    assert(!feed_allowed("elsewhere/DotDock",primary,backup)&&!feed_allowed(backup,primary));
    assert(redirect_allowed("https://github.com/example-owner/DotDock/releases/download/dotdock-ota-12/dotdock.manifest",primary,true));
    assert(!redirect_allowed("https://github.com/example-owner/DotDock/releases/download/dotdock-ota-12/dotdock.manifest",backup,true));
    assert(!redirect_allowed("https://github.com/example-owner/DotDock-Releases/releases/download/dotdock-ota-12/dotdock-esp32s3.bin",primary,false));
    assert(asset_url(backup,12)=="https://github.com/example-owner/DotDock-Releases/releases/download/dotdock-ota-12/dotdock-esp32s3.bin");
    assert(manifest_url(repo)=="https://github.com/example/DotDock-Releases/releases/latest/download/dotdock.manifest");
    assert(asset_url(repo,12)=="https://github.com/example/DotDock-Releases/releases/download/dotdock-ota-12/dotdock-esp32s3.bin");
    assert(redirect_allowed("https://github.com/example/DotDock-Releases/releases/download/dotdock-ota-12/dotdock.manifest",repo,true));
    assert(redirect_allowed("https://release-assets.githubusercontent.com/a/b?x=abcd",repo,false));
    assert(redirect_allowed("https://objects.githubusercontent.com/a/b",repo,false));
    for(auto path:{"http://release-assets.githubusercontent.com/a","https://evil.test/a","https://release-assets.githubusercontent.com.evil.test/a",
              "https://github.com@evil.test/","https://github.com:443/a","https://github.com/other/Repo/releases/download/dotdock-ota-12/dotdock.manifest",
              "https://github.com/example/DotDock-Releases/releases/download/dotdock-ota-12/dotdock.manifest/extra",
              "https://github.com/example/DotDock-Releases/releases/download/dotdock-ota-12/dotdock-esp32s3.bin",
              "https://objects.githubusercontent.com/a#frag","https://objects.githubusercontent.com/a\\evil"})
        assert(!redirect_allowed(path,repo,true));
    std::cout<<"OTA manifest: strict size/version/model/sequence/signature envelope and redirect policy PASS\n";
}
