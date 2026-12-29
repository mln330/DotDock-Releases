// Standalone host fixture for the exact transfer function used by loopback.cpp.
// No microphones, playback, audio files, network, or generated audio.
#include "loopback_transfer.hpp"
#include <array>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>
using wisp::ErrorCode;
using wisp::Result;
using wisp::app::detail::exact_audio_frames;
using wisp::app::detail::erase_audio_frames;

int main() {
    std::array<int16_t, 8> scratch{};
    size_t calls = 0;
    auto partial = [&](int16_t* p, size_t n) {
        assert(p == scratch.data() + calls * 2);
        assert(n == scratch.size() - calls * 2);
        ++calls;
        return Result<size_t>::ok(2);
    };
    assert(exact_audio_frames(scratch.data(), scratch.size(), partial)==ErrorCode::Ok);
    assert(calls == 4);
    for (size_t bad : {size_t{0},size_t{9}}) {
        calls=0;
        assert(exact_audio_frames(scratch.data(),scratch.size(),[&](int16_t*,size_t){
            ++calls;return Result<size_t>::ok(bad);
        })==ErrorCode::DeviceFailure);
        assert(calls==1);
    }
    calls=0;
    assert(exact_audio_frames(scratch.data(),scratch.size(),[&](int16_t*,size_t){
        return Result<size_t>::ok(calls++==0?2:0);
    })==ErrorCode::DeviceFailure);
    assert(calls==2);
    calls=0;
    assert(exact_audio_frames(scratch.data(),scratch.size(),[&](int16_t*,size_t){
        return calls++==0?Result<size_t>::ok(2):Result<size_t>::err(ErrorCode::IoError);
    })==ErrorCode::IoError);
    assert(calls==2);
    scratch.fill(0x1234);
    erase_audio_frames(scratch.data(),scratch.size());
    for(auto value:scratch) assert(value==0);
    std::cout<<"PASS full and fragmented transfers; zero, oversized, and I/O error fail; buffer erased\n";
}
