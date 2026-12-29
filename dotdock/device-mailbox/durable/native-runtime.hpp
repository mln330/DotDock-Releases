#pragma once
#include "native-esp-adapter.hpp"
#include "idle-native-client.hpp"
#if CONFIG_IDF_TARGET_ESP32S3 && defined(DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST)
#include "esp-native-frame.hpp"
#endif
namespace wisp::shell {class DotDockHome;}
namespace ddprod {
// Physical-panel runtime. Its storage handle must already be initialized
// protected, verified by the hardware boot policy. No raw LAN/USB data sink.
// A separate owner-private encrypted viewer is required for screenless boards.
class NativeRuntime {
 NvsStore storage_;DurableLink link_;TrustedTime time_;std::string origin_;
 IdleViewScope idleScope_=IdleViewScope::Disabled;
 std::shared_ptr<EspHttpsSession> https_;Transport transport_;Enrollment enrollment_;DurableDeviceClient client_;
 uint64_t next_=0,gestureNext_=0;bool waitingVoice_=false;bool restored_=false,renderConfirmed_=false;uint64_t workExpires_=0,dashboardRetry_=0;bool dashboardShown_=false,receivedDashboard_=false,statusDenied_=false;uint64_t unlinkNext_=0;bool unlinkWriteFailed_=false;int64_t nativeVoiceStartUs_=0;bool earlyNativeIntent_=false,voiceFailed_=false,viewAcked_=false;
 IdleCadence idleCadence_;bool statusPolledThisTick_=false;
 public:
 NativeRuntime(nvs_handle_t,bool verifiedProtected,std::string_view origin,TrustedTime);
 NativeRuntime(ProtectedStore& protectedStorage,std::string_view origin,TrustedTime,
               std::string_view approvedProtectedWorkOrigin={},bool dashboardEnabled=false);
 bool restore();bool beginUnlink();bool unlinkPending()const{return link_.unlinkPending();}bool unlinkWriteFailed()const{return unlinkWriteFailed_;}bool canChangeOrigin(){const auto s=enrollment_.step();return !unlinkWriteFailed_&&(s==EnrollmentStep::Idle||s==EnrollmentStep::Failed)&&link_.canEnroll();}bool startEnrollment();std::string offer()const;std::string_view compareCode()const;
 bool compare(std::string_view);void cancelEnrollment();EnrollmentStep enrollmentStep()const;
 bool pushToTalk();
 bool nativeAudioEnabled()const{return idleScope_==IdleViewScope::ProtectedWorkOnly||idleScope_==IdleViewScope::ProtectedDashboard;}
 bool beginNativeIntent();
 bool cancelNativeIntent();
 bool submitNativeAudio(std::span<uint8_t> wav,const std::function<bool()>& cancelled={});
 enum class NativePlaybackResult { Waiting, Ready, Unavailable };
 NativePlaybackResult fetchNativePlayback(std::vector<uint8_t>& pcm);
 bool viewAcked()const{return viewAcked_;}
 void finishNativeAudio();
 std::string_view voiceRequestId()const{return client_.pendingRequest();}
 // Caller renders only into a verified private display sink. Poll returns
 // the authenticated, schema-validated native view, never any raw key.
 bool tick(std::string& view);
 bool idleReadDue(uint64_t mono)const;
 IdleReadStatus pollIdle(uint64_t mono,unsigned localMask,IdleSnapshot&,const std::function<bool()>& cancelled={});
 bool renderPublicVoice(wisp::shell::DotDockHome&,std::string_view);
 bool renderPrivate(wisp::shell::DotDockHome&,std::string_view,bool privateSinkVerified);
 bool renderedVoice();
#if CONFIG_IDF_TARGET_ESP32S3 && defined(DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST)
 bool beginNativeFrame(EspFrameSession&);
 bool beginMirrorFrame(EspFrameSession&,uint64_t expires,bool talk);
 bool pollMirror(MirrorCommand&);
 bool finishNativeFrame(EspFrameSession&,FramePacket&);
 bool publishNativeFrame(const FramePacket&);
#endif
 bool isLinked()const;
 std::string linkedBox()const;
 std::string appScope()const;
 uint64_t voiceReplyExpiry()const{return client_.viewExpires();}
 bool waitingVoice()const{return waitingVoice_;}
 bool nativeVoiceAvailable()const{const auto now=time_?time_():0;return now&&!client_.voicePending(now);}
 bool takeVoiceFailed(){const bool failed=voiceFailed_;voiceFailed_=false;return failed;}
 VoicePollStage voicePollStage()const{return client_.voicePollStage();}
 bool takeStatusDenied(){const bool denied=statusDenied_||(client_.takeStatusDenied()&&nativeAudioEnabled());statusDenied_=false;if(denied){workExpires_=0;dashboardShown_=false;}return denied;}
};
}
