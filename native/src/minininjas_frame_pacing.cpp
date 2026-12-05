#include "minininjas_frame_pacing.h"

#include "minininjas_cpu_topology.h"
#include "minininjas_frame_limiter.h"

#include <rex/logging.h>

#include <cstdint>
#include <cstdio>
#include <vector>

#if defined(__linux__)
#include <sched.h>
#endif

namespace minininjas::pacing {
namespace {

FrameLimiter g_limiter;
int g_target_fps = 30;

bool ReadMaxFreqKhz(int cpu, uint64_t& out) {
  char path[96];
  std::snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", cpu);
  std::FILE* f = std::fopen(path, "r");
  if (!f) return false;
  unsigned long long value = 0;
  const int ok = std::fscanf(f, "%llu", &value);
  std::fclose(f);
  out = value;
  return ok == 1 && value > 0;
}

}  // namespace

void Configure(int fps) {
  g_target_fps = fps < 0 ? 0 : fps;
  g_limiter.Start(g_target_fps);
  REXLOG_INFO("frame pacing: target {} fps ({})", g_target_fps,
              g_target_fps == 0 ? "uncapped" : "capped");
}

void ApplyBigCoreAffinity() {
#if defined(__linux__)
  std::vector<uint64_t> freqs;
  for (int cpu = 0;; ++cpu) {
    uint64_t khz = 0;
    if (!ReadMaxFreqKhz(cpu, khz)) break;
    freqs.push_back(khz);
  }
  if (freqs.empty()) {
    REXLOG_INFO("frame pacing: cpufreq data unavailable, affinity unchanged");
    return;
  }
  const std::vector<int> big = minininjas::cpu::BigCoreIndices(freqs);
  cpu_set_t set;
  CPU_ZERO(&set);
  for (int cpu : big) CPU_SET(cpu, &set);
  if (sched_setaffinity(0, sizeof(set), &set) == 0) {
    REXLOG_INFO("frame pacing: pinned to {} of {} cpus", big.size(), freqs.size());
  } else {
    REXLOG_WARN("frame pacing: sched_setaffinity failed, affinity unchanged");
  }
#endif
}

void WaitForFrameSlot() { g_limiter.Wait(); }

void Shutdown() { g_limiter.Stop(); }

}  // namespace minininjas::pacing
