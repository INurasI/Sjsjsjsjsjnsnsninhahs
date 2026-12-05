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

// The profile actually used: the one the player picked, or the detected one
// when the player picked "auto".
std::string Effective(const settings::Settings& settings);

// Applies the profile. Call it before the runtime is built: the presenter
// reads the present mode when it picks a swapchain, and the texture cache
// reads its memory limits when it is created.
void Apply(const settings::Settings& settings);

}  // namespace minininjas::profiles
