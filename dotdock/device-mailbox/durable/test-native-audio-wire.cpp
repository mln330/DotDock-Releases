#include "native-audio-wire.hpp"
#include <cassert>
#include <iostream>
using namespace ddprod;
int main(){
 std::vector<uint8_t> b(AudioMin,0);assert(wavHeader(b)&&validWav(b));
 assert(getU32(b.data()+24)==16000&&getU32(b.data()+40)==3200);
 b[24]=0;assert(!validWav(b));assert(wavHeader(b));
 std::vector<uint8_t> max(AudioMax,0);assert(wavHeader(max)&&validWav(max));max.push_back(0);assert(!wavHeader(max)&&!validWav(max));
 constexpr uint64_t now=1800000000000ULL;NativeAudioContext c{"https://fixture-protected.chatgpt.site",std::string(64,'a'),std::string(32,'b'),std::string(32,'c'),now+60000};
 assert(validAudioContext(c,now));assert(!validAudioContext(c,now+60000));assert(validAudioContext(c,now-61000)&&!validAudioContext(c,now-240001)
        &&validAudioContext(c,now+60000,true)&&!validAudioContext(c,now+90000,true));
 assert(withinReplyLease(now+119999,now+120000)&&!withinReplyLease(now+120000,now+120000)&&!withinReplyLease(now+120001,now+120000)&&!withinReplyLease(0,now+120000));
 const auto n=std::string(32,'d'),proof=audioProofText("offer",c,now,n);
 assert(proof=="dotdock/native-audio/offer/v1\n"+c.origin+"\n"+c.owner+"\n"+c.box+"\n"+c.request+"\n1800000060000\n1800000000000\n"+n);
 assert(playbackAad(c,n,b.size())=="dotdock/native-audio/playback/v1\n"+c.origin+"\n"+c.owner+"\n"+c.box+"\n"+c.request+"\n1800000060000\n"+n+"\n3244");
 std::string_view proofStage;
 const std::string waiting="{\"audio\":\"waiting\",\"proof\":\""+std::string(64,'a')+"\"}";
 assert(parsePlaybackStage(waiting,proofStage)==PlaybackStage::Waiting&&proofStage==std::string(64,'a'));
 const std::string missing="{\"audio\":\"unavailable\",\"proof\":\""+std::string(64,'b')+"\"}";
 assert(parsePlaybackStage(missing,proofStage)==PlaybackStage::Unavailable);
 assert(parsePlaybackStage("{\"audio\":\"waiting\",\"proof\":\"abc\"}",proofStage)==PlaybackStage::Invalid);
 assert(parsePlaybackStage(waiting+"x",proofStage)==PlaybackStage::Invalid);
 std::cout<<"PASS native PCM wire boundaries, canonical WAV, exact request proof and playback AAD\n";
}
