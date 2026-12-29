#pragma once

#include <cstddef>
#include <cstdint>

#include "wisp/base/result.hpp"

namespace wisp::app::detail {

// Only a complete capture/playback counts as a hardware diagnostic pass.
// Positive partial transfers are legal; zero or impossible counts fail closed.
template<class Transfer>
ErrorCode exact_audio_frames(int16_t* samples, size_t count, Transfer transfer) {
    size_t total = 0;
    while (total < count) {
        const size_t remaining = count - total;
        auto result = transfer(samples + total, remaining);
        if (!result) return result.error().code;
        const size_t frames = result.value();
        if (frames == 0 || frames > remaining) return ErrorCode::DeviceFailure;
        total += frames;
    }
    return ErrorCode::Ok;
}

// Do not leave recorded speech in a released heap buffer. Volatile stores
// maintain the clear even under optimization.
inline void erase_audio_frames(int16_t* samples, size_t count) {
    volatile int16_t* p = samples;
    while (count-- != 0) *p++ = 0;
}

}  // namespace wisp::app::detail
