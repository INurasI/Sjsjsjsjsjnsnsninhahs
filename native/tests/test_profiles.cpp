// Host check of the vendor profiles.
//
// A profile decides three things: which present mode the presenter asks for,
// how it waits for the vertical blank, and how much memory the texture cache
// may take. The last one is the dangerous one: a phone with 2-3 GB of RAM
// that is asked for a 768 MB cache is a phone that gets killed by the
// low-memory killer in the middle of a level.
//
// This file is built by native/tests/CMakeLists.txt on the host.

#include "minininjas_profiles.h"

#include <cstdio>
#include <string>

namespace {

int failures = 0;

#define CHECK(cond)                                             \
  do {                                                          \
    if (!(cond)) {                                              \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                               \
    }                                                           \
  } while (0)

using minininjas::profiles::PresetFor;

}  // namespace

int main() {
  // Adreno: relaxed FIFO, no mailbox (the driver does not offer it), and
  // the SDK's own cache limits.
  {
    const auto preset = PresetFor("adreno");
    CHECK(preset.mailbox == false);
    CHECK(preset.fifo_relaxed == true);
    CHECK(preset.cache_soft_mb == 384);
    CHECK(preset.cache_hard_mb == 768);
  }

  // Mali: relaxed FIFO, and a smaller cache: a Mali-G57 phone has 2-3 GB of
  // RAM in total.
  {
    const auto preset = PresetFor("mali");
    CHECK(preset.mailbox == false);
    CHECK(preset.fifo_relaxed == true);
    CHECK(preset.cache_soft_mb == 160);
    CHECK(preset.cache_hard_mb == 320);
  }

  // HiSilicon: strict FIFO, because the vertical blank handling in these
  // drivers is the least predictable.
  {
    const auto preset = PresetFor("helio");
    CHECK(preset.mailbox == false);
    CHECK(preset.fifo_relaxed == false);
    CHECK(preset.cache_soft_mb == 160);
    CHECK(preset.cache_hard_mb == 320);
  }

  // The generic profile keeps the SDK's defaults.
  {
    const auto preset = PresetFor("generic");
    CHECK(preset.mailbox == true);
    CHECK(preset.fifo_relaxed == true);
    CHECK(preset.cache_soft_mb == 384);
    CHECK(preset.cache_hard_mb == 768);
  }

  // An unknown name must not fall through to something expensive: it gets
  // the generic profile, like an unknown GPU does.
  {
    const auto preset = PresetFor("something-else");
    CHECK(preset.cache_hard_mb == 768);
    const auto empty = PresetFor("");
    CHECK(empty.cache_hard_mb == 768);
  }

  // The cache limits must stay in the order the SDK expects: the soft limit
  // is the one the cache tries to stay under, the hard one is where it is
  // cut. A hard limit below the soft one would make the cache thrash.
  for (const char* profile : {"adreno", "mali", "helio", "generic"}) {
    const auto preset = PresetFor(profile);
    CHECK(preset.cache_soft_mb > 0);
    CHECK(preset.cache_hard_mb > preset.cache_soft_mb);
  }

  if (failures == 0) {
    std::printf("profiles: all checks passed\n");
    return 0;
  }
  std::printf("profiles: %d check(s) failed\n", failures);
  return 1;
}
