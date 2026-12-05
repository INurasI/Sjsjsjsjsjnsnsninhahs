#include "minininjas_cpu_topology.h"

#include <algorithm>

namespace minininjas::cpu {

std::vector<int> BigCoreIndices(const std::vector<uint64_t>& max_freq_khz) {
  std::vector<int> all;
  all.reserve(max_freq_khz.size());
  for (int i = 0; i < static_cast<int>(max_freq_khz.size()); ++i) all.push_back(i);
  if (max_freq_khz.size() < 2) return all;

  const auto [lo, hi] = std::minmax_element(max_freq_khz.begin(), max_freq_khz.end());
  if (*lo == *hi) return all;  // one cluster: nothing to exclude

  std::vector<int> big;
  for (int i = 0; i < static_cast<int>(max_freq_khz.size()); ++i) {
    if (max_freq_khz[i] > *lo) big.push_back(i);
  }
  return big;
}

}  // namespace minininjas::cpu
