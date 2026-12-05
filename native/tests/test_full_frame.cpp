// Host check of the render mode patch.
//
// This is the one place where the port writes into the game's own data. If
// it writes the wrong thing, the picture is broken; if it writes into a
// table it does not understand, the picture is broken in a way nobody can
// predict. So the two rules that matter are checked here: the table is
// rewritten only when it is the one this port knows, and what it is
// rewritten to is the single region the port promises.
//
// This file is built by native/tests/CMakeLists.txt on the host.

#include "minininjas_full_frame.h"

#include <cstdio>
#include <vector>

namespace {

int failures = 0;

#define CHECK(cond)                                             \
  do {                                                          \
    if (!(cond)) {                                              \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                               \
    }                                                           \
  } while (0)

using minininjas::full_frame::kModeBytes;
using minininjas::full_frame::kOriginalMode;
using minininjas::full_frame::PatchResult;
using minininjas::full_frame::ReadWord;
using minininjas::full_frame::ScaledSize;
using minininjas::full_frame::WriteWord;

// The table as it is in the executable: big endian words.
std::vector<uint8_t> OriginalTable() {
  std::vector<uint8_t> bytes(kModeBytes, 0);
  for (size_t i = 0; i < kOriginalMode.size(); ++i) {
    WriteWord(bytes, i, kOriginalMode[i]);
  }
  return bytes;
}

bool IsOriginal(const std::vector<uint8_t>& bytes) {
  for (size_t i = 0; i < kOriginalMode.size(); ++i) {
    if (ReadWord(bytes, i) != kOriginalMode[i]) {
      return false;
    }
  }
  return true;
}

}  // namespace

int main() {
  // The sizes the settings screen promises.
  const auto full = ScaledSize(100);
  CHECK(full.width == 1280);
  CHECK(full.height == 720);
  const auto medium = ScaledSize(85);
  CHECK(medium.width == 1088);
  CHECK(medium.height == 608);
  const auto low = ScaledSize(75);
  CHECK(low.width == 960);
  CHECK(low.height == 544);
  // Both smaller sizes are multiples of 16, which is what the game's own
  // tiling needs.
  CHECK(medium.width % 16 == 0);
  CHECK(medium.height % 16 == 0);
  CHECK(low.width % 16 == 0);
  CHECK(low.height % 16 == 0);

  // Words survive a round trip.
  {
    std::vector<uint8_t> bytes(kModeBytes, 0);
    WriteWord(bytes, 3, 0x01020304);
    CHECK(ReadWord(bytes, 3) == 0x01020304);
    CHECK(bytes[12] == 0x01 && bytes[15] == 0x04);
  }

  // The original table is rewritten into one region.
  {
    auto bytes = OriginalTable();
    const auto result = minininjas::full_frame::PatchMode(bytes, 1280, 720);
    CHECK(result == PatchResult::Applied);
    CHECK(ReadWord(bytes, 0) == 1280);  // width
    CHECK(ReadWord(bytes, 1) == 720);   // height
    CHECK(ReadWord(bytes, 2) == 2);     // MSAA, unchanged
    CHECK(ReadWord(bytes, 3) == 1);     // one region, not four strips
    CHECK(ReadWord(bytes, 4) == 0);     // left
    CHECK(ReadWord(bytes, 5) == 0);     // top
    CHECK(ReadWord(bytes, 6) == 1280);  // right
    CHECK(ReadWord(bytes, 7) == 720);   // bottom
  }

  // The same, but smaller: the game renders fewer pixels and the presenter
  // scales the result up.
  {
    auto bytes = OriginalTable();
    const auto result = minininjas::full_frame::PatchMode(bytes, 960, 544);
    CHECK(result == PatchResult::Applied);
    CHECK(ReadWord(bytes, 0) == 960);
    CHECK(ReadWord(bytes, 1) == 544);
    CHECK(ReadWord(bytes, 3) == 1);
    CHECK(ReadWord(bytes, 6) == 960);
    CHECK(ReadWord(bytes, 7) == 544);
  }

  // A table that is already patched is recognized and left alone, so
  // applying the patch twice is not a problem.
  {
    auto bytes = OriginalTable();
    CHECK(minininjas::full_frame::PatchMode(bytes, 1280, 720) == PatchResult::Applied);
    const auto copy = bytes;
    CHECK(minininjas::full_frame::PatchMode(bytes, 1280, 720) == PatchResult::AlreadyApplied);
    CHECK(bytes == copy);
  }

  // A table this port does not know is NOT touched. This is the rule that
  // keeps an unknown revision of the game from turning into a black screen.
  {
    auto bytes = OriginalTable();
    WriteWord(bytes, 0, 1024);  // a different width: another revision
    const auto copy = bytes;
    const auto result = minininjas::full_frame::PatchMode(bytes, 1280, 720);
    CHECK(result == PatchResult::UnexpectedImage);
    CHECK(bytes == copy);
  }

  // Neither is a table that was already changed by something else.
  {
    auto bytes = OriginalTable();
    WriteWord(bytes, 7, 999);
    const auto copy = bytes;
    CHECK(minininjas::full_frame::PatchMode(bytes, 1280, 720) == PatchResult::UnexpectedImage);
    CHECK(bytes == copy);
  }

  // A buffer that is too short is refused.
  {
    std::vector<uint8_t> bytes(kModeBytes - 4, 0);
    const auto copy = bytes;
    CHECK(minininjas::full_frame::PatchMode(bytes, 1280, 720) == PatchResult::UnexpectedImage);
    CHECK(bytes == copy);
  }

  // Sizes that make no sense are refused, and nothing is written.
  {
    auto bytes = OriginalTable();
    const auto copy = bytes;
    CHECK(minininjas::full_frame::PatchMode(bytes, 0, 720) == PatchResult::UnexpectedImage);
    CHECK(minininjas::full_frame::PatchMode(bytes, 1280, 0) == PatchResult::UnexpectedImage);
    CHECK(minininjas::full_frame::PatchMode(bytes, 2560, 1440) == PatchResult::UnexpectedImage);
    CHECK(minininjas::full_frame::PatchMode(bytes, 1280, 1440) == PatchResult::UnexpectedImage);
    CHECK(bytes == copy);
    CHECK(IsOriginal(bytes));
  }

  if (failures == 0) {
    std::printf("full frame: all checks passed\n");
    return 0;
  }
  std::printf("full frame: %d check(s) failed\n", failures);
  return 1;
}
