// Per-vendor tuning.
//
// The port runs the same code on every phone, but the phones are not the
// same: an Adreno, a Mali and a HiSilicon GPU disagree about present modes,
// about how much memory a texture cache may use, and about how much of the
// frame they can afford. A profile is the set of SDK settings that suits one
// family of GPUs.
//
// The settings are applied as SDK cvars. Two of them live in the GPU plugin
// (librexgpu-xenos.so), which is not loaded yet when the port starts, so they
// are handed over as environment variables: the cvar system reads REX_<NAME>
// when a flag registers, and the plugin registers its flags when it is
// loaded. Setting them any earlier would silently do nothing.
//
// Nothing here is a guess about how fast a GPU is. Every value is a setting
// the SDK already exposes, chosen because the vendor's driver is known to
// misbehave with the alternative, and every one of them can be overridden by
// the player from the settings screen.

#pragma once

#include "minininjas_settings.h"

namespace minininjas::profiles {

// What a profile asks the SDK for.
struct Preset {
  // Mailbox is triple buffering: the guest renders into a back buffer and
  // the display takes it when it is ready. Mali does not implement it at
  // all, and on Adreno it is not worth the risk.
  bool mailbox;
  // Relaxed FIFO is FIFO with a shorter wait. Strict FIFO is safer on the
  // drivers that mis-predict the vertical blank.
  bool fifo_relaxed;
  // Megabytes of texture cache the GPU may keep.
  int cache_soft_mb;
  int cache_hard_mb;
};

// The preset for a profile name. "generic" keeps the SDK's own defaults,
// which are tuned for a desktop GPU with plenty of memory.
inline Preset PresetFor(const std::string& profile) {
  if (profile == "adreno") {
    // Adreno: FIFO with a relaxed wait. Mailbox is not offered by the
    // driver, so asking for it only makes the presenter try and fall back.
    return Preset{false, true, 384, 768};
  }
  if (profile == "mali") {
    // Mali: FIFO with a relaxed wait, and a smaller texture cache: a phone
    // with a Mali-G57 has 2-3 GB of RAM in total, and the SDK's 768 MB hard
    // limit can ask for more than the system will give.
    return Preset{false, true, 160, 320};
  }
  if (profile == "helio") {
    // HiSilicon: strict FIFO. The vertical blank handling in these drivers
    // is the least predictable of the three, and a relaxed wait shows up as
    // an uneven frame time.
    return Preset{false, false, 160, 320};
  }
  return Preset{true, true, 384, 768};
}

// The profile actually used: the one the player picked, or the detected one
// when the player picked "auto".
std::string Effective(const settings::Settings& settings);

// Applies the profile. Call it before the runtime is built: the presenter
// reads the present mode when it picks a swapchain, and the texture cache
// reads its memory limits when it is created.
void Apply(const settings::Settings& settings);

}  // namespace minininjas::profiles
