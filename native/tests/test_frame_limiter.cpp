// Host check of the frame limiter.
//
// The limiter decides how many frames the game is allowed to show. Getting it
// wrong is visible at once: either the game runs faster than the limit, or it
// stutters every few seconds because the deadline drifted.
//
// This file is built by native/tests/CMakeLists.txt on the host. It needs
// neither the NDK nor a device.

#include "minininjas_frame_limiter.h"

#include <chrono>
#include <cstdio>
#include <thread>

namespace {

using Clock = std::chrono::steady_clock;

int failures = 0;

#define CHECK(cond)                                             \
  do {                                                          \
    if (!(cond)) {                                              \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                               \
    }                                                           \
  } while (0)

}  // namespace

int main() {
  // Unlimited: nothing waits at all, and the limiter says so.
  minininjas::limiter::SetLimit(0);
  CHECK(minininjas::limiter::Limit() == 0);
  CHECK(minininjas::limiter::WaitForFrame() == 0);

  // 60 FPS: the first call waits a whole frame, and the number it reports is
  // the time it really slept. The frame clock needs that number to work out
  // how long the machine actually had to work.
  minininjas::limiter::SetLimit(60);
  CHECK(minininjas::limiter::Limit() == 60);
  const auto before = Clock::now();
  const int64_t waited = minininjas::limiter::WaitForFrame();
  const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - before);
  CHECK(waited > 0);
  CHECK(waited <= elapsed.count() + 1000000);
  CHECK(elapsed.count() > 15000000);  // roughly one 60 Hz frame
  CHECK(elapsed.count() < 25000000);

  // The deadline does not drift: ten calls take about ten frames, not eleven.
  const auto start = Clock::now();
  for (int i = 0; i < 10; ++i) {
    minininjas::limiter::WaitForFrame();
  }
  const auto ten = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start);
  CHECK(ten.count() > 150000000);
  CHECK(ten.count() < 200000000);

  // A frame that took longer than the interval does not lead to a burst of
  // catch-up frames: the next call returns at once.
  std::this_thread::sleep_for(std::chrono::milliseconds(60));
  CHECK(minininjas::limiter::WaitForFrame() < 5000000);

  // Changing the limit restarts the deadline, so the change does not produce
  // a burst either.
  minininjas::limiter::SetLimit(30);
  CHECK(minininjas::limiter::WaitForFrame() > 10000000);  // a fresh 30 FPS interval

  if (failures == 0) {
    std::printf("limiter: all checks passed\n");
    return 0;
  }
  std::printf("limiter: %d check(s) failed\n", failures);
  return 1;
}
