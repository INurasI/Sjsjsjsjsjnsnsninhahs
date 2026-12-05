#pragma once

// The game's render mode table.
//
// The table lives at a fixed address in the executable and describes how the
// game sets up its surfaces: the size of the frame buffer, the MSAA mode,
// and the rectangles the XDK's tiling works on.
//
// The original table renders the picture as four 320x720 strips. The port
// replaces that with a single region, because the strip layout exists for
// the Xbox 360's tiling rules and costs a lot of extra work everywhere else.
//
// The same table is also where the render resolution comes from: writing a
// smaller width and height makes the game render its surfaces smaller, and
// the presenter scales the result back up to the screen. That is the port's
// resolution setting: it lowers the pixels the GPU has to fill, which is the
// only thing that really costs frames on a weak phone.
//
// Sizes are rounded to a multiple of 16 in both directions: the game's own
// rectangles are 16-pixel aligned (the strips are 320x720), and the XDK's
// tiling works on 16-pixel tiles.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace minininjas::full_frame {

constexpr uint32_t kModeAddress = 0x826A3F60;
constexpr size_t kModeBytes = 80;
// Original image: width, height, MSAA enum, count, four D3DRECTs.
// sub_8213D370 sizes the surfaces from these rects, while sub_821688B8
// passes the same count/rects to XDK BeginTiling (sub_82440298).
constexpr std::array<uint32_t, 20> kOriginalMode = {
    1280, 720, 2, 4,
    0,   0, 320, 720,
    320, 0, 640, 720,
    640, 0, 960, 720,
    960, 0, 1280, 720};

// The game's own resolution, and the MSAA mode it asks for.
constexpr uint32_t kBaseWidth = 1280;
constexpr uint32_t kBaseHeight = 720;
constexpr uint32_t kMsaaMode = 2;

inline uint32_t ReadWord(std::span<const uint8_t> bytes, size_t word) {
  const auto* p = bytes.data() + word * 4;
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | uint32_t(p[3]);
}

inline void WriteWord(std::span<uint8_t> bytes, size_t word, uint32_t value) {
  auto* p = bytes.data() + word * 4;
  for (size_t i = 0; i < 4; ++i) p[i] = uint8_t(value >> (24 - 8 * i));
}

inline uint32_t Align16(uint32_t value) { return (value + 8u) & ~15u; }

struct RenderSize {
  uint32_t width = kBaseWidth;
  uint32_t height = kBaseHeight;
};

// The resolution for a percentage of the game's own 1280x720.
//
// 100% is the game's own resolution and is left exactly as it is. 85% is
// 1088x608 and 75% is 960x544, both rounded to 16-pixel tiles. The aspect
// ratio moves by less than a percent, which nobody can see.
inline RenderSize ScaledSize(int percent) {
  if (percent >= 95) {
    return RenderSize{kBaseWidth, kBaseHeight};
  }
  if (percent >= 80) {
    return RenderSize{Align16(kBaseWidth * 85 / 100), Align16(kBaseHeight * 85 / 100)};
  }
  return RenderSize{Align16(kBaseWidth * 75 / 100), Align16(kBaseHeight * 75 / 100)};
}

enum class PatchResult { Applied, AlreadyApplied, UnexpectedImage };

// What the patch did, in words, for the diagnostics the player can see.
// Set by the port, not by the patch itself: the header has no state.
void SetStatus(const std::string& status);
std::string Status();

// Patches the table so the game renders one region of width x height.
//
// The table is only written when it still holds the values this port knows,
// which are the ones of the executable revision the port was built for. A
// different revision is reported instead of being overwritten: writing over
// an unknown table would corrupt the game's render setup, and a black screen
// is a much worse answer than a resolution the player did not ask for.
inline PatchResult PatchMode(std::span<uint8_t> bytes, uint32_t width, uint32_t height) {
  if (bytes.size() < kModeBytes) return PatchResult::UnexpectedImage;
  if (width == 0 || height == 0 || width > kBaseWidth || height > kBaseHeight) {
    return PatchResult::UnexpectedImage;
  }

  // The target: one rectangle covering the whole surface.
  const std::array<uint32_t, 8> target = {width, height, kMsaaMode, 1, 0, 0, width, height};

  bool already_applied = true;
  for (size_t i = 0; i < target.size(); ++i) {
    if (ReadWord(bytes, i) != target[i]) {
      already_applied = false;
      break;
    }
  }
  if (already_applied) return PatchResult::AlreadyApplied;

  bool original = true;
  for (size_t i = 0; i < kOriginalMode.size(); ++i) {
    if (ReadWord(bytes, i) != kOriginalMode[i]) {
      original = false;
      break;
    }
  }
  if (!original) return PatchResult::UnexpectedImage;

  for (size_t i = 0; i < target.size(); ++i) {
    WriteWord(bytes, i, target[i]);
  }
  return PatchResult::Applied;
}

}  // namespace minininjas::full_frame
