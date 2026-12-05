// Host tests for the pure parts of frame pacing.
// Build: g++ -std=c++20 -Wall -Wextra -pthread -I native/src
//        native/tests/test_frame_pacing.cpp native/src/minininjas_cpu_topology.cpp
// Run:   ./a.out
#include "minininjas_cpu_topology.h"
#include "minininjas_frame_limiter.h"

#include <chrono>
#include <cstdio>
#include <thread>

static int failures = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

using minininjas::cpu::BigCoreIndices;

int main() {
  // 3 little + 4 mid + 1 prime (3+4+1). CPU 3 is a MID core: the old n/2
  // assumption would wrongly treat it as little.
  {
    std::vector<uint64_t> f = {1800000, 1800000, 1800000, 2200000, 2200000,
                               2200000, 2200000, 2800000};
    auto big = BigCoreIndices(f);
    CHECK((big == std::vector<int>{3, 4, 5, 6, 7}));
  }
  // 4+3+1 (Snapdragon 8 Gen 1 style): little = 0..3.
  {
    std::vector<uint64_t> f = {1800000, 1800000, 1800000, 1800000, 2400000,
                               2400000, 2400000, 2800000};
    auto big = BigCoreIndices(f);
    CHECK((big == std::vector<int>{4, 5, 6, 7}));
  }
  // One cluster: nothing excluded.
  {
    std::vector<uint64_t> f = {2000000, 2000000, 2000000, 2000000};
    CHECK(BigCoreIndices(f).size() == 4);
  }
  // Missing or single-CPU data: safe default is all CPUs.
  CHECK(BigCoreIndices({}).empty());
  CHECK(BigCoreIndices({1500000}).size() == 1);

  // FrameLimiter: 30 fps means ~33 ms between frames.
  {
    minininjas::FrameLimiter lim;
    CHECK(lim.Start(30));
    CHECK(lim.Wait());  // first frame passes immediately
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 5; ++i) CHECK(lim.Wait());
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - t0)
                  .count();
    // 5 frames at 30 fps = ~166 ms. Allow scheduler slack on both sides.
    CHECK(ms >= 150 && ms <= 260);
    std::printf("30 fps: 5 frames took %lld ms\n", static_cast<long long>(ms));
    lim.Stop();
    CHECK(!lim.Wait());  // stopped: returns false, no frame presented
  }
  // 0 = uncapped: never blocks.
  {
    minininjas::FrameLimiter lim;
    lim.Start(0);
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 100; ++i) lim.Wait();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - t0)
                  .count();
    CHECK(ms < 50);
  }
  // Out-of-range fps is rejected.
  {
    minininjas::FrameLimiter lim;
    CHECK(!lim.Start(-1));
    CHECK(!lim.Start(241));
  }
  std::printf(failures ? "FAILED: %d\n" : "all tests passed\n", failures);
  return failures ? 1 : 0;
}
