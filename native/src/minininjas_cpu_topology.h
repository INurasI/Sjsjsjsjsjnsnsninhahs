#pragma once

// Pure CPU-topology logic, kept free of platform calls so it can be tested on
// the host. Input is the per-CPU maximum clock (kHz) as read from
// /sys/devices/system/cpu/cpuN/cpufreq/cpuinfo_max_freq.
//
// Why not "the lower half of CPU numbers is little": on 3+4+1 SoCs (3 little,
// 4 mid, 1 prime) CPU 3 is a mid core, and assuming n/2 leaves it idle. The
// cluster is identified by clock instead. Same approach as the GTA V Android
// port (andrewnakas/gtav-recomp#88), which measured 18-25 fps -> 30 fps.

#include <cstdint>
#include <vector>

namespace minininjas::cpu {

// Returns the CPU indices that are NOT in the lowest-clock cluster. If every
// CPU reports the same clock, or the data is missing, returns all CPUs: the
// caller then runs threads anywhere, which is the safe default.
std::vector<int> BigCoreIndices(const std::vector<uint64_t>& max_freq_khz);

}  // namespace minininjas::cpu
