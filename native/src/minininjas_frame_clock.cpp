// The guest frame clock.
//
// The SDK has no per-presented-guest-frame callback, and counting repaints of
// the UI thread would report the window's rate rather than the game's. So
// sdk/src/graphics/vulkan/command_processor.cpp calls a weak symbol right before
// it hands a swapped frame to the presenter, and this file provides it.
//
// Weak means the SDK still links and runs without it: every other title, and
// the SDK built on its own, simply leave the symbol null and the hook call is
// skipped. Only this port defines it, so only this port gets a frame counter.
//
// The same hook is where the frame limiter lives: the game decides how fast
// it produces frames, the port decides how many of them are shown. It is also
// where the frame's work is measured for the Android performance hint: the
// time between two frames, minus the time the limiter spent sleeping, is how
// long the machine actually had to work.

#include "minininjas_frame_limiter.h"
#include "minininjas_gamepad.h"
#include "minininjas_performance_hint.h"

#include <chrono>
#include <cstdint>

namespace {
using Clock = std::chrono::steady_clock;

int64_t Ticks() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch())
      .count();
}
}  // namespace

extern "C" void rex_guest_frame_presented_hook() {
  static int64_t previous = 0;
  static int64_t previous_wait = 0;
  const int64_t now = Ticks();
  const int64_t interval = previous != 0 ? now - previous : 0;
  previous = now;

  minininjas::gamepad::UpdateFrameClock();

  // The limiter's wait is the port's own doing, not the game's work, so it
  // comes off the total before the frame is reported to the system. The wait
  // that has to come off is the one from the *previous* frame: that is the
  // time between the two hooks that was spent sleeping rather than working.
  const int64_t work = interval > previous_wait ? interval - previous_wait : 0;
  previous_wait = minininjas::limiter::WaitForFrame();
  minininjas::hint::ReportFrame(work);
}
