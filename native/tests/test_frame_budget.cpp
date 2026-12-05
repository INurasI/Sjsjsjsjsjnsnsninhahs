// Host check of the frame budget the port tells the Android system about.
//
// This is the rule that decides how hard the phone is allowed to work: too
// small and the system keeps the big cores slow, too large and the system
// stops paying attention. It is pure arithmetic, so it can be checked
// without a phone.
//
// This file is built by native/tests/CMakeLists.txt on the host.

#include "minininjas_frame_budget.h"

#include <cstdio>

namespace {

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
  using minininjas::budget::TargetFrameNanos;

  // Off: there is no budget at all, whatever the frame rate is.
  CHECK(TargetFrameNanos(false, 0, 0) == 0);
  CHECK(TargetFrameNanos(false, 30, 16'666'666) == 0);
  CHECK(TargetFrameNanos(false, 60, 0) == 0);

  // A frame limit is the player's own number and wins over the panel.
  CHECK(TargetFrameNanos(true, 30, 0) == 33'333'333);
  CHECK(TargetFrameNanos(true, 60, 0) == 16'666'666);
  CHECK(TargetFrameNanos(true, 30, 8'333'333) == 33'333'333);
  CHECK(TargetFrameNanos(true, 60, 8'333'333) == 16'666'666);

  // Without a limit the panel decides: a 120 Hz screen gets 8.3 ms, not the
  // 16.7 ms of a 60 Hz one.
  CHECK(TargetFrameNanos(true, 0, 8'333'333) == 8'333'333);
  CHECK(TargetFrameNanos(true, 0, 16'666'666) == 16'666'666);
  CHECK(TargetFrameNanos(true, 0, 11'111'111) == 11'111'111);

  // A system that does not say gets the ordinary 60 Hz frame.
  CHECK(TargetFrameNanos(true, 0, 0) == 16'666'666);

  // A nonsensical limit is treated as no limit rather than as a budget of
  // zero: a zero budget would tell the system the work is free.
  CHECK(TargetFrameNanos(true, -1, 8'333'333) == 8'333'333);
  CHECK(TargetFrameNanos(true, -1, 0) == 16'666'666);

  if (failures == 0) {
    std::printf("frame budget: all checks passed\n");
    return 0;
  }
  std::printf("frame budget: %d check(s) failed\n", failures);
  return 1;
}
