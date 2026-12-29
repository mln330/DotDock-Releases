// Actual host OpenSSL AES-GCM fixture; no live account/device data.
#define main sealed_storage_baseline_test
#include "test-sealed-store.cpp"
#undef main
#include "sealed-origin.hpp"
int main(){
 const std::string original="https://original.fixture.chatgpt.site",chosen="https://new.fixture.chatgpt.site";
 Crypto digest{.digest=[](std::string_view s,Key& out){unsigned len=0;return EVP_Digest(s.data(),s.size(),out.data(),&len,EVP_sha256(),nullptr)==1&&len==out.size();}};
 auto initLink=[&](Link& l,std::string_view site){l.box.fill(1);l.owner.fill(2);l.reader.fill(3);l.status.fill(4);digest.digest(site,l.site);};
 Raw raw;SealedRecords s(raw,crypto(7),true);SealedLinkStore links(s);WifiStore wifi(s);OriginStore origins(s,links,digest);
 WifiCredentials wifiCred;assert(wifiCred.set("Fixture WiFi","fixture-pass-123"));assert(wifi.save(wifiCred));const auto wifiCipher=raw.db["dd_wifi_s1"];
 std::string selected;assert(origins.resolve("",selected)&&selected.empty());assert(raw.db.count("dd_origin_s1")==0);
 for(auto bad:{"http://a.chatgpt.site","https://chatgpt.site","https://a.chatgpt.site/","https://a.chatgpt.site?x","https://a.chatgpt.site:443","https://a@b.chatgpt.site","https://a..b.chatgpt.site","https://a-.chatgpt.site","https://A.chatgpt.site","https://dotdock-display-test-lab.fake.chatgpt.site","https://dotdock-device-link-commissioning.fake.chatgpt.site"})assert(!origins.select(bad));
 assert(!origins.select("https://"+std::string(64,'a')+".chatgpt.site"));
 assert(origins.select(chosen));assert(raw.db["dd_wifi_s1"]==wifiCipher);
 auto oc=raw.db["dd_origin_s1"];assert(std::search(oc.begin(),oc.end(),chosen.begin(),chosen.end())==oc.end());
 SealedRecords reboot(raw,crypto(7),true);SealedLinkStore rlinks(reboot);OriginStore restored(reboot,rlinks,digest);assert(restored.resolve("",selected)&&selected==chosen);
 Link current;initLink(current,chosen);DurableLink link(rlinks);assert(link.activate(current,current.site));assert(!restored.select(original));
 assert(link.markUnlinkPending()&&!restored.select(original));assert(restored.resolve("",selected)&&selected==chosen);
 assert(link.finishUnlink()&&restored.select(original));assert(restored.resolve("",selected)&&selected==original&&raw.db["dd_wifi_s1"]==wifiCipher);
 // Independent bootstrap migration: old link v1 exists; default must match
 // exact digest before it can become generic persistent selected origin.
 Raw legacy;SealedRecords lr(legacy,crypto(7),true);SealedLinkStore ll(lr);OriginStore lo(lr,ll,digest);
 Link old;initLink(old,original);DurableLink oldLink(ll);assert(oldLink.activate(old,old.site));
 const auto oldCipher=legacy.db["dd_link_s1"];assert(!lo.resolve("",selected));assert(!lo.resolve(chosen,selected));assert(legacy.db.count("dd_origin_s1")==0);
 legacy.fail=true;assert(!lo.resolve(original,selected)&&legacy.db["dd_link_s1"]==oldCipher);legacy.fail=false;
 assert(lo.resolve(original,selected)&&selected==original&&legacy.db["dd_link_s1"]==oldCipher);
 SealedRecords generic(legacy,crypto(7),true);SealedLinkStore gl(generic);OriginStore go(generic,gl,digest);
 assert(go.resolve("",selected)&&selected==original);assert(!go.select(chosen));
 auto valid=legacy.db["dd_origin_s1"];legacy.db["dd_origin_s1"].back()^=1;assert(!go.resolve(original,selected)&&!go.select(chosen));legacy.db["dd_origin_s1"]=valid;
 SealedRecords wrong(legacy,crypto(8),true);SealedLinkStore wl(wrong);OriginStore wo(wrong,wl,digest);assert(!wo.resolve(original,selected));
 // A valid sealed origin paired to a mismatching sealed link also fails closed.
 Raw mismatch;SealedRecords mr(mismatch,crypto(7),true);SealedLinkStore ml(mr);OriginStore mo(mr,ml,digest);assert(mo.select(chosen));DurableLink mlink(ml);assert(mlink.activate(old,old.site));assert(!mo.resolve(original,selected)&&!mo.select(original));
 std::cout<<"PASS strict Site origin selection, AES-GCM sealed persistence, no owner URL default required for generic, legacy digest-checked atomic migration, active/pending link denial, erase only after simulated revoke, wrong root/tamper/mismatch, Wi-Fi unchanged. Synthetic fixtures.\n";
}
