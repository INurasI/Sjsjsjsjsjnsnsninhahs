// Player-facing settings of the port.
//
// The native layer has no settings screen: the Java launcher owns the UI,
// writes this file into the app's private directory, and the native side reads
// it when the game starts. Live changes (frame limit, FPS counter) go through
// SetKey() and take effect without a restart.
//
// The format is a plain "key = value" list, one per line, so both sides can
// read it without a parser library: the Java side writes it with
// FileOutputStream, the native side with std::ifstream. Unknown keys are
// ignored on read and rejected on write, so a file written by a newer build
// does not break an older one.

#pragma once

#include <string>

namespace minininjas::settings {

struct Settings {
  // Draw the frame rate over the game.
  bool fps_counter = true;
  // Frames per second the port is allowed to present: 0 = as fast as the
  // device manages, otherwise 30 or 60.
  int fps_limit = 0;
  // Internal render resolution, in percent of the game's own 1280x720.
  // Only 100, 85 and 75 are offered.
  int render_scale_pct = 100;
  // Wait for the display's vertical blank between frames.
  bool vsync = true;
  // Show the on-screen gamepad.
  bool touch_controls = true;
  // Tell the Android system how long a frame takes, so the big cores stay at
  // a clock that fits the work (Android 13 and later).
  bool performance_hint = true;
  // Which vendor profile to use: auto, adreno, mali, helio or generic.
  std::string gpu_profile = "auto";
  // Graphics API: "vulkan" today. "opengl" is accepted and reported as
  // unavailable instead of silently doing nothing.
  std::string api = "vulkan";
};

// Where the settings file lives. The launcher passes the app's private files
// directory; without it the port falls back to the SDK's own user folder.
void SetDirectory(const std::string& directory);

// A copy, not a reference: the directory can be set from the launcher's
// thread while the game thread reads it.
std::string Directory();
std::string FilePath();

// Reads the file. A missing, unreadable or malformed file yields the
// defaults, and a malformed line is skipped instead of failing the whole
// file: a half-written settings file must not stop the game from starting.
Settings Load();

// Writes the file. Returns false when the file could not be written, which
// the launcher reports instead of pretending the change was saved.
bool Save(const Settings& settings);

// The values currently in effect. Live changes go through SetKey().
Settings Current();
void SetCurrent(const Settings& settings);

// Single key access, used by the JNI bridge. SetKey() rejects unknown keys
// and out-of-range values, and returns false in that case.
bool SetKey(const std::string& key, const std::string& value);
std::string GetKey(const std::string& key);

// The render scale actually applied, after clamping to a supported value.
int ClampRenderScale(int percent);

// The frame limit actually applied, after clamping to a supported value.
int ClampFpsLimit(int fps);

}  // namespace minininjas::settings
