#include "minininjas_profiles.h"

#include <cstdlib>
#include <string>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "minininjas_gpu.h"

namespace minininjas::profiles {
namespace {

// Sets an SDK cvar. Returns false when the cvar does not exist, which is
// not an error: it means the SDK was built without that feature.
bool SetCvar(const char* name, const char* value) {
  if (rex::cvar::SetFlagByName(name, value)) {
    return true;
  }
  REXLOG_INFO("[profile] cvar {} is not available in this build", name);
  return false;
}

// The same, but through the environment: the cvar system applies REX_<NAME>
// when the flag registers, which is the only way to reach a cvar that lives
// in the GPU plugin before the plugin is loaded.
void SetEnvCvar(const char* name, const char* value) {
  const std::string variable = std::string("REX_") + name;
  setenv(variable.c_str(), value, 1);
}

}  // namespace

std::string Effective(const settings::Settings& settings) {
  if (settings.gpu_profile != "auto" && !settings.gpu_profile.empty()) {
    return settings.gpu_profile;
  }
  const auto& info = gpu::Detect();
  return info.profile.empty() ? std::string("generic") : info.profile;
}

void Apply(const settings::Settings& settings) {
  const auto profile = Effective(settings);
  const auto preset = PresetFor(profile);

  // Without vertical blank waiting the guest is never blocked by the
  // display, which is what allows a frame rate above the panel's refresh
  // rate. The picture can tear, which is why it is the player's choice and
  // not the default.
  const bool immediate = !settings.vsync;

  SetCvar("vulkan_allow_present_mode_immediate", immediate ? "true" : "false");
  SetCvar("vulkan_allow_present_mode_mailbox", preset.mailbox ? "true" : "false");
  SetCvar("vulkan_allow_present_mode_fifo_relaxed", preset.fifo_relaxed ? "true" : "false");

  // The texture cache lives in the GPU plugin, which is loaded after this
  // point: hand the limits over through the environment.
  SetEnvCvar("texture_cache_memory_limit_soft", std::to_string(preset.cache_soft_mb).c_str());
  SetEnvCvar("texture_cache_memory_limit_hard", std::to_string(preset.cache_hard_mb).c_str());

  REXLOG_INFO("[profile] {} profile: immediate={} mailbox={} fifo_relaxed={} cache={}/{} MB",
              profile, immediate ? "on" : "off", preset.mailbox ? "on" : "off",
              preset.fifo_relaxed ? "on" : "off", preset.cache_soft_mb, preset.cache_hard_mb);
}

}  // namespace minininjas::profiles
