// The frame budget the port tells the Android system about.
//
// This is the one rule of the performance hint that can be checked without a
// phone, so it lives in its own header with no dependencies: the logic is
// pure, and the host tests in native/tests/ read it directly.
//
// The rest of the hint (the session, the threads, the reports) needs the
// system, and there is nothing to check about it off-device.

#pragma once

#include <cstdint>

namespace minininjas::budget {

// The frame period used when the system does not say how often it wants to
// be called: an ordinary 60 Hz frame.
inline constexpr int64_t kFallbackFrameNanos = 1'000'000'000LL / 60;

// The budget of one frame, in nanoseconds.
//
//   enabled == false            the hint is off, there is no budget at all
//   fps_limit > 0               the player's own limit is the truth:
//                               30 frames a second is a 33.3 ms frame
//   fps_limit == 0              the game is not limited, so the budget is one
//                               display refresh. The system says how long
//                               that is; a 120 Hz panel gets 8.3 ms, not the
//                               16.7 ms of a 60 Hz one.
//   preferred_rate_nanos == 0   the system did not say, so the ordinary
//                               60 Hz frame is used
inline constexpr int64_t TargetFrameNanos(bool enabled, int fps_limit,
                                          int64_t preferred_rate_nanos) {
  if (!enabled) {
    return 0;
  }
  if (fps_limit > 0) {
    return 1'000'000'000LL / fps_limit;
  }
  if (preferred_rate_nanos > 0) {
    return preferred_rate_nanos;
  }
  return kFallbackFrameNanos;
}

}  // namespace minininjas::budget
