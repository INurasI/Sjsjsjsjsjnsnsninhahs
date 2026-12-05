// Which vendor a GPU string belongs to.
//
// The vendor decides the profile: the present mode the presenter asks for
// and the limits the texture cache gets. A GPU that is put in the wrong
// group gets the wrong tuning, and there is no way to see the mistake from
// inside the game.
//
// The strings are the ones the drivers actually report, so they are kept
// here as data, away from the EGL query that produces them. That makes the
// rule readable and checkable: the host tests in native/tests/ feed it the
// names real phones report.

#pragma once

#include "minininjas_gpu.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace minininjas::gpu {

inline std::string LowerCase(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return value;
}

inline bool Contains(const std::string& text, const char* needle) {
  return text.find(needle) != std::string::npos;
}

// Which group the renderer and vendor strings belong to.
//
// `software` is set when the device has no real GPU: a software rasterizer
// cannot run the game at any speed, and the launcher has to say so.
inline Vendor ClassifyVendor(const std::string& renderer, const std::string& vendor,
                              bool* software) {
  const auto text = LowerCase(renderer + " " + vendor);
  *software = Contains(text, "swiftshader") || Contains(text, "llvmpipe") ||
              Contains(text, "software") || Contains(text, "android emulator");
  if (*software) {
    return Vendor::kOther;
  }
  if (Contains(text, "adreno")) {
    return Vendor::kAdreno;
  }
  // "Maleoon" is Huawei's own GPU (Kirin 9000 and later); it behaves like
  // the Mali it replaced, but it is not an Arm part.
  if (Contains(text, "mali") || Contains(text, "immortalis")) {
    return Vendor::kMali;
  }
  if (Contains(text, "maleoon") || Contains(text, "helio") || Contains(text, "kirin") ||
      Contains(text, "hisilicon")) {
    return Vendor::kHelio;
  }
  // PowerVR and anything else: the generic profile.
  return Vendor::kOther;
}

// The profile name for a group: the key in the settings file.
inline const char* ProfileName(Vendor vendor) {
  switch (vendor) {
    case Vendor::kAdreno:
      return "adreno";
    case Vendor::kMali:
      return "mali";
    case Vendor::kHelio:
      return "helio";
    case Vendor::kUnknown:
    case Vendor::kOther:
    default:
      return "generic";
  }
}

}  // namespace minininjas::gpu
