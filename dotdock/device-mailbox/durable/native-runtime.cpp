#include "native-runtime.hpp"
#if CONFIG_IDF_TARGET_ESP32S3
#include "esp-sealed-store.hpp"
#include "esp-protected-wifi.hpp"
#include "esp-native-audio-http.hpp"
#include <cstdio>
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
#include "esp-native-frame.hpp"
#endif
#endif
#include "wisp/shell/dotdock_scene.hpp"
#include "wisp/shell/dotdock_home.hpp"
#include "wisp/shell/dotdock_public_app.hpp"
#include "wisp/shell/dotdock_idle_cards.hpp"
#include <new>
namespace ddprod {
#if CONFIG_IDF_TARGET_ESP32S3
// No text, IDs, account fields, keys, addresses, audio lengths or wire data.
static void voiceMetric(const char* stage,int64_t since,bool ok){
 if(since>0)std::printf("DDVOICE1 stage=%s elapsed_ms=%lld ok=%d\n",stage,
  static_cast<long long>((esp_timer_get_time()-since)/1000),ok?1:0);
}
#endif
static bool validateNative(std::string_view s){return bool(wisp::shell::dotdock::validate_scene(s));}
Decoder espNativeDecoder(){return nativeDecoder(ddmail::psa_decipher,validateNative);}
NativeRuntime::NativeRuntime(nvs_handle_t h,bool verified,std::string_view origin,TrustedTime t):
 storage_(h,verified),link_(storage_),time_(std::move(t)),origin_(origin),
 https_(std::make_shared<EspHttpsSession>()),transport_(espTransport(time_,https_)),
 enrollment_(link_,espCrypto(),transport_,origin),
 client_(link_,espCrypto(),transport_,nativeDecoder(ddmail::psa_decipher,validateNative,idleScope_),origin){}
NativeRuntime::NativeRuntime(ProtectedStore& protectedStorage,std::string_view origin,TrustedTime t,
                             std::string_view approvedProtectedWorkOrigin,bool dashboardEnabled):
 storage_(0,false),link_(protectedStorage),time_(std::move(t)),origin_(origin),
 idleScope_(protectedStorage.available()&&siteOrigin(approvedProtectedWorkOrigin)&&approvedProtectedWorkOrigin==origin?
            (dashboardEnabled?IdleViewScope::ProtectedDashboard:IdleViewScope::ProtectedWorkOnly):IdleViewScope::Disabled),
 https_(std::make_shared<EspHttpsSession>()),transport_(espTransport(time_,https_)),
 enrollment_(link_,espCrypto(),transport_,origin),
 client_(link_,espCrypto(),transport_,nativeDecoder(ddmail::psa_decipher,validateNative,idleScope_),origin){}
bool NativeRuntime::restore(){restored_=enrollment_.restore();return restored_&&link_.active();}
 bool NativeRuntime::beginUnlink(){
  // Hide/stop normal runtime even if sealing the pending flag fails.
  waitingVoice_=renderConfirmed_=earlyNativeIntent_=viewAcked_=false;nativeVoiceStartUs_=0;https_->reset();workExpires_=dashboardRetry_=0;dashboardShown_=receivedDashboard_=statusDenied_=false;client_.resetSession();
  unlinkWriteFailed_=!link_.markUnlinkPending();unlinkNext_=0;
  return !unlinkWriteFailed_;
 }
bool NativeRuntime::startEnrollment(){const auto now=time_?time_():0;return now&&!unlinkPending()&&!unlinkWriteFailed()&&enrollment_.begin(now);}
std::string NativeRuntime::offer()const{return enrollment_.publicOffer();}
std::string_view NativeRuntime::compareCode()const{return enrollment_.comparisonCode();}
bool NativeRuntime::compare(std::string_view code){const auto now=time_?time_():0;return now&&enrollment_.confirmCompared(code,now);}
void NativeRuntime::cancelEnrollment(){enrollment_.cancelPending();}
EnrollmentStep NativeRuntime::enrollmentStep()const{return enrollment_.step();}
bool NativeRuntime::isLinked()const{return link_.active()&&!unlinkWriteFailed();}
std::string NativeRuntime::linkedBox()const{const auto* l=link_.linked();return l?tohex(l->box):std::string{};}
std::string NativeRuntime::appScope()const{const auto* l=link_.linked();return l&&isLinked()?tohex(l->owner)+tohex(l->site)+tohex(l->box):std::string{};}
bool NativeRuntime::pushToTalk(){const auto now=time_?time_():0;if(!now||!isLinked()||!client_.requestVoice(now))return false;waitingVoice_=true;renderConfirmed_=viewAcked_=false;next_=now+2000;return true;}
bool NativeRuntime::beginNativeIntent(){
#if CONFIG_IDF_TARGET_ESP32S3 && defined(DOTDOCK_VOICE_PREWAKE)
 // Caller is the sole durable task and invokes only after real PTT Start.
 // The independent capture task may record concurrently; never wake at idle.
 const auto now=time_?time_():0;
 if(!nativeAudioEnabled()||!now||!isLinked()||waitingVoice_||earlyNativeIntent_)return false;
 voiceFailed_=false;earlyNativeIntent_=client_.requestVoice(now,true,true);return earlyNativeIntent_;
#else
 return false;
#endif
}
bool NativeRuntime::cancelNativeIntent(){
#if CONFIG_IDF_TARGET_ESP32S3
 // Covers recording intent, uploading, queued/claimed request and playback.
 const auto* l=link_.linked();const auto now=time_?time_():0;
 waitingVoice_=false;renderConfirmed_=viewAcked_=false;
 if(client_.pendingRequest().empty()){earlyNativeIntent_=false;return true;}
 if(!l||!now)return false;
 earlyNativeIntent_=false;
 NativeAudioContext c{origin_,tohex(l->owner),tohex(l->box),std::string(client_.pendingRequest()),client_.pendingExpiry()};
 std::string body,nonce;
 const bool fresh=now<c.expires;
 if(!audioProof(*l,c,"cancel",now,{},body,nonce)){if(!fresh)client_.clearVoiceRequest();return false;}
 const auto r=https_->post(origin_,"/durable/device/voice/audio-cancel",body,256,now>=1600000000000ULL);
 const bool ok=r.status==200&&r.body=="{\"cancelled\":true}";
 // Failed/ambiguous cancel before expiry retains exact ID, preventing a
 // second wake until expiry; at expiry clear locally after one cleanup attempt.
 if(ok||!fresh)client_.clearVoiceRequest();
 return ok;
#else
 return false;
#endif
}
bool NativeRuntime::submitNativeAudio(std::span<uint8_t> wav,const std::function<bool()>& cancelled){
#if CONFIG_IDF_TARGET_ESP32S3
 nativeVoiceStartUs_=esp_timer_get_time();const auto requestStart=nativeVoiceStartUs_;
 const auto fail=[&](){if(!cancelled||!cancelled())cancelNativeIntent();https_->reset();voiceMetric("submit_failed",nativeVoiceStartUs_,false);nativeVoiceStartUs_=0;ddmail::wipe(wav);return false;};
 if(!nativeAudioEnabled()||!validWav(wav)||(cancelled&&cancelled()))return fail();
#ifdef DOTDOCK_VOICE_PREWAKE
 if(!earlyNativeIntent_||!client_.voicePending(time_?time_():0))return fail();
 waitingVoice_=true;renderConfirmed_=viewAcked_=false;next_=(time_?time_():0)+2000;
#else
 if(!pushToTalk())return fail();
#endif
 voiceMetric("request",requestStart,true);
 const auto* l=link_.linked();if(!l)return fail();
 NativeAudioContext c{origin_,tohex(l->owner),tohex(l->box),std::string(client_.pendingRequest()),client_.pendingExpiry()};
 std::string body,nonce;auto now=time_?time_():0;CaptureGrant g;
 if(!audioProof(*l,c,"offer",now,{},body,nonce))return fail();
 const auto offerStart=esp_timer_get_time();
 auto offer=https_->postAudio(origin_,"/durable/device/voice/audio-offer",body,{}, {},now>=1600000000000ULL);now=time_?time_():0;
 voiceMetric("offer",offerStart,offer.status==200);
 if((cancelled&&cancelled())||offer.status!=200||!parseCaptureGrant(std::string_view(reinterpret_cast<const char*>(offer.bytes.data()),offer.bytes.size()),c,now,g))return fail();
 const auto cryptoStart=esp_timer_get_time();SealedAudio sealed;if(!sealNativeAudio(g,wav,now,sealed))return fail();
 voiceMetric("seal",cryptoStart,true);
 now=time_?time_():0;
 const auto extra=g.grant+"\n"+sealed.epk+"\n"+sealed.iv+"\n"+std::to_string(sealed.length)+"\n"+sealed.digest;
 if(!audioProof(*l,c,"upload",now,extra,body,nonce,true)){ddmail::wipe(sealed.cipher);return fail();}
 body+=",\"grant\":\""+g.grant+"\",\"epk\":\""+sealed.epk+"\",\"iv\":\""+sealed.iv+"\",\"length\":"+std::to_string(sealed.length)+",\"digest\":\""+sealed.digest+"\"}";
 if(cancelled&&cancelled()){ddmail::wipe(sealed.cipher);return fail();}
 const auto uploadStart=esp_timer_get_time();
 auto sent=https_->postAudio(origin_,"/durable/device/voice/audio-upload",{},sealed.cipher,body,now>=1600000000000ULL);ddmail::wipe(sealed.cipher);
 voiceMetric("upload",uploadStart,sent.status==202);
 if(sent.status!=202||(cancelled&&cancelled()))return fail();
 auto parsed=wisp::from_json(std::string_view(reinterpret_cast<const char*>(sent.bytes.data()),sent.bytes.size()),3);if(!parsed||parsed.value().type()!=wisp::Value::Type::Map)return fail();
 const auto* id=parsed.value().find("request_id");const auto* wake=parsed.value().find("wake");
 const bool queued=id&&id->type()==wisp::Value::Type::String&&id->as_string()==c.request&&wake&&wake->type()==wisp::Value::Type::String&&wake->as_string()=="queued";
 if(!queued){return fail();}
 voiceMetric("capture_done_to_event_queued",nativeVoiceStartUs_,true);earlyNativeIntent_=false;return true;
#else
 (void)wav;(void)cancelled;return false;
#endif
}
NativeRuntime::NativePlaybackResult NativeRuntime::fetchNativePlayback(std::vector<uint8_t>& pcm){
#if CONFIG_IDF_TARGET_ESP32S3
 ddmail::wipe(pcm);pcm.clear();if(!nativeAudioEnabled()||!waitingVoice_||!viewAcked_)return NativePlaybackResult::Unavailable;const auto* l=link_.linked();if(!l)return NativePlaybackResult::Unavailable;
 const auto now=time_?time_():0;if(!withinReplyLease(now,client_.viewExpires()))return NativePlaybackResult::Unavailable;NativeAudioContext c{origin_,tohex(l->owner),tohex(l->box),std::string(client_.pendingRequest()),client_.pendingExpiry()};
 std::string body,nonce;if(!audioProof(*l,c,"playback-poll",now,{},body,nonce))return NativePlaybackResult::Unavailable;
 const auto playbackStart=esp_timer_get_time();auto w=https_->postAudio(origin_,"/durable/device/voice/audio-playback-v2",body,{}, {},now>=1600000000000ULL);
 const auto checked=time_?time_():0;
 if(w.status==202&&withinReplyLease(checked,client_.viewExpires())){
  std::string_view proof;auto stage=parsePlaybackStage(std::string_view(reinterpret_cast<const char*>(w.bytes.data()),w.bytes.size()),proof);
  Key digest{};const auto text=stage==PlaybackStage::Waiting?"waiting":"unavailable";
  const auto valid=stage!=PlaybackStage::Invalid&&ddmail::psa_hmac(l->reader,audioProofText("playback-stage",c,now,nonce,text),digest);
  auto expected=tohex(digest);wipe(digest);unsigned diff=0;
  if(proof.size()==expected.size())for(size_t i=0;i<proof.size();++i)diff|=unsigned(proof[i]^expected[i]);else diff=1;
  ddmail::wipe(w.bytes);
  return valid&&!diff&&stage==PlaybackStage::Waiting?NativePlaybackResult::Waiting:NativePlaybackResult::Unavailable;
 }
 // Only authenticated pending may be polled again. A denied or lost
 // one-use audio response cannot distinguish consumption: terminal.
 const bool ok=w.status==200&&withinReplyLease(checked,client_.viewExpires())&&openNativePlayback(c,l->status,nonce,w.bytes,checked,pcm);ddmail::wipe(w.bytes);
 if(!ok){ddmail::wipe(pcm);pcm.clear();return NativePlaybackResult::Unavailable;}
 voiceMetric("playback_http_decrypt",playbackStart,true);voiceMetric("speaker_ready",nativeVoiceStartUs_,true);return NativePlaybackResult::Ready;
#else
 (void)pcm;return NativePlaybackResult::Unavailable;
#endif
}
void NativeRuntime::finishNativeAudio(){
 // Caller only invokes following verified view ACK and completed one-use playback.
 if(!viewAcked_||!waitingVoice_)return;
 #if CONFIG_IDF_TARGET_ESP32S3
 voiceMetric("speaker_finished",nativeVoiceStartUs_,true);
#endif
 client_.clearVoiceRequest();waitingVoice_=renderConfirmed_=viewAcked_=false;nativeVoiceStartUs_=0;
 const auto now=time_?time_():0;next_=now?now+10000:0;
}
bool NativeRuntime::renderPublicVoice(wisp::shell::DotDockHome& home,std::string_view view){
 if(!isLinked()||!waitingVoice_||!client_.waitingForRenderAck()||view.empty())return false;
 const auto now=time_?time_():0;if(now<1600000000000ULL||client_.viewExpires()<=now||validateNativeStatus(view))return false;
 auto parsed=wisp::from_json(view,12);if(!parsed||parsed.value().type()!=wisp::Value::Type::Map)return false;
 const auto* id=parsed.value().find("view_id");if(!id||id->type()!=wisp::Value::Type::String||id->as_string()!="voice-"+std::string(client_.pendingRequest()))return false;
 return bool(home.show_view(view));
}
bool NativeRuntime::renderPrivate(wisp::shell::DotDockHome& home,std::string_view view,bool privateSinkVerified){
 if(!privateSinkVerified||!isLinked()||view.empty())return false;
 const auto now=time_?time_():0,expiry=client_.viewExpires(),issued=client_.viewIssued();
 if(now<1600000000000ULL||expiry<=now||issued>now+30000)return false;
 if(validateNativeStatus(view)){
  if(!nativeAudioEnabled()||expiry-now>7200000||!(receivedDashboard_&&idleScope_==IdleViewScope::ProtectedDashboard?validateDashboardStatus(view):validateWorkOnlyStatus(view)))return false;
  const auto age=issued<=now?(now-issued)/1000:0;
  home.set_status_link(true);
  const bool applied=home.apply_status_snapshot(view,static_cast<unsigned>(expiry-now),static_cast<unsigned>(age));
  if(applied){workExpires_=expiry;dashboardShown_=receivedDashboard_;}
  return applied;
 }
 // The caller must wait for actual frame completion before renderedVoice().
 if(!waitingVoice_||expiry-now>120000)return false;
 auto p=wisp::from_json(view,12);const auto* id=p&&p.value().type()==wisp::Value::Type::Map?p.value().find("view_id"):nullptr;
 if(id&&id->type()==wisp::Value::Type::String&&id->as_string()=="voice-"+std::string(client_.pendingRequest())&&wisp::shell::dotdock::public_snapshot(view))
  return bool(home.show_public_view(view,issued,static_cast<unsigned>(expiry-now)));
 return bool(home.show_view(view));
}
#if CONFIG_IDF_TARGET_ESP32S3 && defined(DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST)
bool NativeRuntime::beginNativeFrame(EspFrameSession& frame){
 const auto now=time_?time_():0,expires=client_.viewExpires();const auto* l=link_.linked();
 return l&&now>=1600000000000ULL&&expires>now&&frame.begin(*l,origin_,now,expires);
}
bool NativeRuntime::beginMirrorFrame(EspFrameSession& frame,uint64_t expires,bool talk){
 const auto now=time_?time_():0;const auto* l=link_.linked();return l&&now>=1600000000000ULL&&expires>now&&expires-now<=30000&&frame.begin(*l,origin_,now,expires,true,talk);
}
bool NativeRuntime::pollMirror(MirrorCommand& command){const auto now=time_?time_():0;return now&&client_.pollMirror(now,command);}
bool NativeRuntime::finishNativeFrame(EspFrameSession& frame,FramePacket& packet){const auto* l=link_.linked();const auto now=time_?time_():0;return l&&now&&frame.finish(*l,now,packet);}
bool NativeRuntime::publishNativeFrame(const FramePacket& p){const auto* l=link_.linked();const auto now=time_?time_():0;return l&&l->last==p.seq&&now&&espPostFrame(*https_,origin_,p,now,true);}
#endif
bool NativeRuntime::renderedVoice(){const auto now=time_?time_():0;if(!now||!client_.waitingForRenderAck()||!client_.voicePending(now)||now>=client_.viewExpires())return false;renderConfirmed_=true;next_=now;
#if CONFIG_IDF_TARGET_ESP32S3
 if(nativeAudioEnabled())voiceMetric("panel_verified",nativeVoiceStartUs_,true);
#endif
 return true;}
bool NativeRuntime::idleReadDue(uint64_t mono)const{
 const auto now=time_?time_():0;
 // Ordinary status poll always wins; at most one optional operation between
 // ticks, never initiate it while recording/request/render/audio is active.
 return nativeAudioEnabled()&&isLinked()&&!waitingVoice_&&!earlyNativeIntent_&&!client_.voicePending(now)&&!statusPolledThisTick_&&idleTime(now)&&now<next_&&idleCadence_.due(mono);
}
IdleReadStatus NativeRuntime::pollIdle(uint64_t mono,unsigned localMask,IdleSnapshot& snapshot,const std::function<bool()>& cancelled){
 using namespace wisp::shell::dotdock;
 snapshot.clear();if(!(localMask&(IdleTrend|IdlePublic))||!idleReadDue(mono)||(cancelled&&cancelled()))return IdleReadStatus::NotAttempted;
 idleCadence_.attempted(mono);
 const auto now=time_?time_():0;
 https_->setIdleCancellation(cancelled);
 auto checked=client_.pollIdle(now,ddmail::psa_decipher,
  [](std::string_view raw,uint64_t issued,uint64_t expires,uint64_t trusted){
   // Validate the entire authorized payload before the durable sequence
   // commit, even if only one of its categories is locally selected.
   std::unique_ptr<IdleFeed> model(new(std::nothrow) IdleFeed);
   if(!model){return false;}
   const bool ok=model->accept(raw,issued,expires,trusted,0,IdleTrend|IdlePublic);model->clear();return ok;
  },snapshot);
 https_->setIdleCancellation({});
 const auto after=time_?time_():0;
 if(checked==IdleReadStatus::Accepted&&(!idleTime(after)||after<now||after>=snapshot.expires||(cancelled&&cancelled()))){snapshot.clear();checked=IdleReadStatus::Invalid;}
 idleCadence_.completed(mono,checked);return checked;
}
bool NativeRuntime::tick(std::string& view){
 statusPolledThisTick_=false;
 view.clear();const auto now=time_?time_():0;if(now<1600000000000ULL)return false;
 if(unlinkWriteFailed_)return false;
 if(link_.unlinkPending()){
  if(now>=unlinkNext_){unlinkNext_=now+5000;if(client_.unlink()){enrollment_.restore();restored_=false;unlinkNext_=0;next_=gestureNext_=workExpires_=dashboardRetry_=0;dashboardShown_=receivedDashboard_=statusDenied_=false;}}
  return false;
 }
 const auto step=enrollment_.poll(now);if(step!=EnrollmentStep::Active||!isLinked())return false;
 if(!waitingVoice_){
  if(nativeAudioEnabled()&&!client_.pendingRequest().empty()&&!client_.voicePending(now)){(void)cancelNativeIntent();next_=now;return false;}
  // Exactly one idle network operation per tick. Give periodic data polling
  // priority when due, then process UI actions before the next gesture poll.
  if(now>=next_){
   const bool dashboard=idleScope_==IdleViewScope::ProtectedDashboard&&now>=dashboardRetry_;
   const bool restore=nativeAudioEnabled()&&(workExpires_<=now||dashboard!=dashboardShown_);
   const auto checker=dashboard?validateDashboardStatus:validateWorkOnlyStatus;
   statusPolledThisTick_=true;
   const bool got=client_.pollView(now,view,restore,dashboard,nativeAudioEnabled()?std::function<bool(std::string_view)>(checker):std::function<bool(std::string_view)>{});
   const auto checked=time_?time_():now;next_=checked+15000;
   if(dashboard&&client_.takeStatusDenied()){
    // Explicit denial/no snapshot: immediately hide a previous dashboard,
    // then retrieve the independent work-only feed. Don't clear an already
    // displayed work-only snapshot every time we probe the optional scope.
    if(dashboardShown_){statusDenied_=true;workExpires_=0;dashboardShown_=false;}
    dashboardRetry_=checked+60000;next_=checked;
    return false;
   }
   if(got)receivedDashboard_=dashboard;
   return got;
  }
  if(!nativeAudioEnabled()&&now>=gestureNext_){
   const bool talk=client_.pollTalkGesture(now);gestureNext_=(time_?time_():now)+4000;
   if(talk)pushToTalk();
  }
  return false;
 }
 if(now<next_)return false;
 if(waitingVoice_){
  next_=now+2000;
  if(viewAcked_){
   if(client_.viewExpires()>now&&client_.voicePending(now))return false;
   if(nativeAudioEnabled()){(void)cancelNativeIntent();}
   waitingVoice_=renderConfirmed_=viewAcked_=false;return false;
  }else if(client_.waitingForRenderAck()){
   if(client_.viewExpires()<=now){if(nativeAudioEnabled())(void)cancelNativeIntent();waitingVoice_=false;renderConfirmed_=false;return false;}
   if(renderConfirmed_&&client_.ackRenderedVoice(now,nativeAudioEnabled())){
#if CONFIG_IDF_TARGET_ESP32S3
    if(nativeAudioEnabled())voiceMetric("ack",nativeVoiceStartUs_,true);
#endif
    if(nativeAudioEnabled()){viewAcked_=true;renderConfirmed_=false;return false;}
    nativeVoiceStartUs_=0;waitingVoice_=false;renderConfirmed_=false;next_=now+10000;return false;}
  }else if(client_.fetchVoiceReply(now,view)){
#if CONFIG_IDF_TARGET_ESP32S3
   if(nativeAudioEnabled())voiceMetric("view_received",nativeVoiceStartUs_,true);
#endif
   return true;}
  const bool failed=client_.voicePollStage()==VoicePollStage::Failed;
  const bool replyExpired=client_.waitingForRenderAck()&&client_.viewExpires()<=now;
  if(client_.voicePending(now)&&!failed&&!replyExpired)return false;
  voiceFailed_=failed;
  if(nativeAudioEnabled())(void)cancelNativeIntent();
  waitingVoice_=false;renderConfirmed_=false;https_->reset();
#if CONFIG_IDF_TARGET_ESP32S3
  if(nativeAudioEnabled())voiceMetric("timeout",nativeVoiceStartUs_,false);
#endif
  nativeVoiceStartUs_=0;
 }
 return false;
}
}
