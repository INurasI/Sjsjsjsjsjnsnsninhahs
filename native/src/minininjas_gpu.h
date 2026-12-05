// What GPU is this device running, and which profile fits it.
//
// The port needs two things from the device: a name to show the player, and a
// vendor to pick the tuning for. The name comes from OpenGL ES, which every
// Android device has, even when its Vulkan driver is missing or broken: the
// ES driver string is the only one that is guaranteed to be there.
//
// The query uses a throwaway 1x1 pbuffer context, because the game's own
// context is a Vulkan surface and asking for a second GL context on it would
// fail. The context is destroyed right after the query.

#pragma once

#include <string>

namespace minininjas::gpu {

enum class Vendor {
  kUnknown,
  kAdreno,   // Qualcomm
  kMali,     // Arm, MediaTek, and Arm's own Immortalis branding
  kHelio,    // HiSilicon, Huawei's Maleoon
  kOther,    // PowerVR, software rasterizers, anything else
};

struct Info {
  // GL_RENDERER, e.g. "Adreno (TM) 740" or "Mali-G57 MC2".
  std::string renderer;
  // GL_VENDOR, e.g. "Qualcomm".
  std::string vendor;
  // GL_VERSION, e.g. "OpenGL ES 3.2 V@0502.0".
  std::string version;
  Vendor vendor_id = Vendor::kUnknown;
  // The profile name used in the settings file: adreno, mali, helio or
  // generic.
  std::string profile = "generic";
  // True when the renderer is a software rasterizer (SwiftShader, ANGLE on
  // a desktop, llvmpipe). Such a device cannot run the game at any speed and
  // the launcher says so.
  bool software = false;
};

// Detects once and caches. Safe to call from any thread; the first call
// does the work.
const Info& Detect();

// A one-line description for the settings screen, e.g.
// "Adreno (TM) 740 (Qualcomm) - adreno profile".
std::string Describe();

}  // namespace minininjas::gpu
