// Storage of the player-facing settings. See minininjas_settings.h.

#include "minininjas_settings.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>
#include <vector>

namespace minininjas::settings {
namespace {

std::mutex g_mutex;
Settings g_current;
// Set by the launcher through JNI. The SDK also has a user folder, but the
// launcher already knows the app's private directory and that is where the
// Java settings screen writes the file.
std::string g_settings_directory;

std::string Trim(const std::string& value) {
  const auto first = value.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return {};
  }
  const auto last = value.find_last_not_of(" \t\r\n");
  return value.substr(first, last - first + 1);
}

std::string Lower(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return value;
}

bool ParseBool(const std::string& value, bool fallback) {
  const auto lowered = Lower(Trim(value));
  if (lowered == "1" || lowered == "true" || lowered == "on" || lowered == "yes") {
    return true;
  }
  if (lowered == "0" || lowered == "false" || lowered == "off" || lowered == "no") {
    return false;
  }
  return fallback;
}

int ParseInt(const std::string& value, int fallback) {
  const auto trimmed = Trim(value);
  if (trimmed.empty()) {
    return fallback;
  }
  try {
    size_t consumed = 0;
    const int parsed = std::stoi(trimmed, &consumed);
    if (consumed != trimmed.size()) {
      return fallback;
    }
    return parsed;
  } catch (...) {
    return fallback;
  }
}

bool IsKnownProfile(const std::string& value) {
  return value == "auto" || value == "adreno" || value == "mali" || value == "helio" ||
         value == "generic";
}

bool IsKnownApi(const std::string& value) { return value == "vulkan" || value == "opengl"; }

}  // namespace

void SetDirectory(const std::string& directory) {
  std::lock_guard lock(g_mutex);
  g_settings_directory = directory;
}

std::string Directory() {
  std::lock_guard lock(g_mutex);
  return g_settings_directory;
}

std::string FilePath() {
  const auto directory = Directory();
  if (directory.empty()) {
    return {};
  }
  std::string path = directory;
  if (path.back() != '/') {
    path += '/';
  }
  path += "settings.ini";
  return path;
}

int ClampRenderScale(int percent) {
  // Only the three steps the port knows how to apply. The game renders at
  // 1280x720 and the mode table is patched in 16-pixel steps, so an
  // arbitrary percentage would be a lie in the settings screen.
  if (percent >= 95) return 100;
  if (percent >= 80) return 85;
  if (percent >= 70) return 75;
  return 100;
}

int ClampFpsLimit(int fps) {
  if (fps <= 0) return 0;
  if (fps <= 30) return 30;
  if (fps <= 60) return 60;
  return 60;
}

Settings Load() {
  Settings settings;
  const auto path = FilePath();
  if (path.empty()) {
    std::lock_guard lock(g_mutex);
    g_current = settings;
    return settings;
  }

  std::ifstream file(path);
  if (!file.is_open()) {
    std::lock_guard lock(g_mutex);
    g_current = settings;
    return settings;
  }

  std::string line;
  while (std::getline(file, line)) {
    const auto trimmed = Trim(line);
    if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';') {
      continue;
    }
    const auto equals = trimmed.find('=');
    if (equals == std::string::npos) {
      continue;
    }
    const auto key = Lower(Trim(trimmed.substr(0, equals)));
    const auto value = Trim(trimmed.substr(equals + 1));
    if (key == "fps_counter") {
      settings.fps_counter = ParseBool(value, settings.fps_counter);
    } else if (key == "fps_limit") {
      settings.fps_limit = ClampFpsLimit(ParseInt(value, settings.fps_limit));
    } else if (key == "render_scale") {
      settings.render_scale_pct = ClampRenderScale(ParseInt(value, settings.render_scale_pct));
    } else if (key == "vsync") {
      settings.vsync = ParseBool(value, settings.vsync);
    } else if (key == "touch_controls") {
      settings.touch_controls = ParseBool(value, settings.touch_controls);
    } else if (key == "performance_hint") {
      settings.performance_hint = ParseBool(value, settings.performance_hint);
    } else if (key == "gpu_profile") {
      const auto lowered = Lower(value);
      if (IsKnownProfile(lowered)) {
        settings.gpu_profile = lowered;
      }
    } else if (key == "api") {
      const auto lowered = Lower(value);
      if (IsKnownApi(lowered)) {
        settings.api = lowered;
      }
    }
    // An unknown key is ignored: a file written by a newer build stays
    // usable by an older one.
  }

  std::lock_guard lock(g_mutex);
  g_current = settings;
  return settings;
}

bool Save(const Settings& settings) {
  const auto path = FilePath();
  if (path.empty()) {
    return false;
  }
  std::ostringstream out;
  out << "# Mini Ninjas settings. Written by the launcher, read by the port.\n";
  out << "fps_counter = " << (settings.fps_counter ? "true" : "false") << "\n";
  out << "fps_limit = " << ClampFpsLimit(settings.fps_limit) << "\n";
  out << "render_scale = " << ClampRenderScale(settings.render_scale_pct) << "\n";
  out << "vsync = " << (settings.vsync ? "true" : "false") << "\n";
  out << "touch_controls = " << (settings.touch_controls ? "true" : "false") << "\n";
  out << "performance_hint = " << (settings.performance_hint ? "true" : "false") << "\n";
  out << "gpu_profile = " << settings.gpu_profile << "\n";
  out << "api = " << settings.api << "\n";

  // Write to a temporary file and rename it, so a crash halfway through
  // cannot leave a half-written settings file behind.
  const auto temporary = path + ".tmp";
  {
    std::ofstream file(temporary, std::ios::trunc);
    if (!file.is_open()) {
      return false;
    }
    file << out.str();
    file.flush();
    if (!file.good()) {
      return false;
    }
  }
  // rename() replaces the destination atomically. Removing the old file
  // first would leave the player without settings if the rename failed.
  if (std::rename(temporary.c_str(), path.c_str()) != 0) {
    std::remove(temporary.c_str());
    return false;
  }
  return true;
}

Settings Current() {
  std::lock_guard lock(g_mutex);
  return g_current;
}

void SetCurrent(const Settings& settings) {
  std::lock_guard lock(g_mutex);
  g_current = settings;
}

bool SetKey(const std::string& key, const std::string& value) {
  Settings settings = Current();
  const auto lowered = Lower(Trim(key));
  bool known = true;
  if (lowered == "fps_counter") {
    settings.fps_counter = ParseBool(value, settings.fps_counter);
  } else if (lowered == "fps_limit") {
    settings.fps_limit = ClampFpsLimit(ParseInt(value, settings.fps_limit));
  } else if (lowered == "render_scale") {
    settings.render_scale_pct = ClampRenderScale(ParseInt(value, settings.render_scale_pct));
  } else if (lowered == "vsync") {
    settings.vsync = ParseBool(value, settings.vsync);
  } else if (lowered == "touch_controls") {
    settings.touch_controls = ParseBool(value, settings.touch_controls);
  } else if (lowered == "performance_hint") {
    settings.performance_hint = ParseBool(value, settings.performance_hint);
  } else if (lowered == "gpu_profile") {
    const auto profile = Lower(Trim(value));
    if (!IsKnownProfile(profile)) {
      return false;
    }
    settings.gpu_profile = profile;
  } else if (lowered == "api") {
    const auto api = Lower(Trim(value));
    if (!IsKnownApi(api)) {
      return false;
    }
    settings.api = api;
  } else {
    known = false;
  }
  if (!known) {
    return false;
  }
  SetCurrent(settings);
  return true;
}

std::string GetKey(const std::string& key) {
  const auto settings = Current();
  const auto lowered = Lower(Trim(key));
  if (lowered == "fps_counter") {
    return settings.fps_counter ? "true" : "false";
  }
  if (lowered == "fps_limit") {
    return std::to_string(settings.fps_limit);
  }
  if (lowered == "render_scale") {
    return std::to_string(settings.render_scale_pct);
  }
  if (lowered == "vsync") {
    return settings.vsync ? "true" : "false";
  }
  if (lowered == "touch_controls") {
    return settings.touch_controls ? "true" : "false";
  }
  if (lowered == "performance_hint") {
    return settings.performance_hint ? "true" : "false";
  }
  if (lowered == "gpu_profile") {
    return settings.gpu_profile;
  }
  if (lowered == "api") {
    return settings.api;
  }
  return {};
}

}  // namespace minininjas::settings
