#include "minininjas_frame_limiter.h"

#include <chrono>
#include <mutex>
#include <thread>

namespace minininjas::limiter {
namespace {

using Clock = std::chrono::steady_clock;

std::mutex g_mutex;
int g_limit = 0;
Clock::time_point g_next_frame{};
bool g_deadline_valid = false;

}  // namespace

void SetLimit(int fps) {
  std::lock_guard lock(g_mutex);
  g_limit = fps > 0 ? fps : 0;
  // The old deadline belongs to the old interval. Starting a new one from
  // now avoids a burst of catch-up frames right after the change.
  g_deadline_valid = false;
}

int Limit() {
  std::lock_guard lock(g_mutex);
  return g_limit;
}

int64_t WaitForFrame() {
  Clock::time_point deadline;
  {
    std::lock_guard lock(g_mutex);
    if (g_limit <= 0) {
      return 0;
    }
    const auto interval = std::chrono::nanoseconds(1'000'000'000LL / g_limit);
    const auto now = Clock::now();
    if (!g_deadline_valid) {
      g_next_frame = now + interval;
      g_deadline_valid = true;
    } else if (g_next_frame <= now) {
      // The frame took longer than the interval: the game is already below
      // the limit, so there is nothing to wait for. Restarting the deadline
      // here also stops a slow frame from being followed by a burst of
      // catch-up frames.
      g_next_frame = now;
    }
    deadline = g_next_frame;
    g_next_frame += interval;
  }

  // Sleeping outside the lock: the guest's other threads (the audio workers
  // and the game's own workers) must not be blocked by the limiter.
  const auto before = Clock::now();
  if (deadline > before) {
    std::this_thread::sleep_until(deadline);
  }
  return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - before).count();
}

}  // namespace minininjas::limiter
