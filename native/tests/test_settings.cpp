// Host check of the settings model.
//
// The settings are the one part of the port that both sides of the app touch:
// the Java screen writes the file, the native side reads it. A mistake here
// is not a crash, it is a game that starts with the wrong options, so the
// rules are worth pinning down.
//
// This file is built by native/tests/CMakeLists.txt on the host. It needs
// neither the NDK nor a device.

#include "minininjas_settings.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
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

constexpr const char* kDirectory = "/tmp/minininjas-host-tests";

void Write(const std::string& text) {
  std::filesystem::create_directories(kDirectory);
  minininjas::settings::SetDirectory(kDirectory);
  std::ofstream file(std::string(kDirectory) + "/settings.ini", std::ios::trunc);
  file << text;
}

}  // namespace

int main() {
  // A missing file yields the defaults, and the performance hint is one of
  // them: the port tells the system how long a frame takes unless the player
  // says otherwise.
  minininjas::settings::SetDirectory("/tmp/minininjas-host-tests/nothing-here");
  auto settings = minininjas::settings::Load();
  CHECK(settings.fps_counter == true);
  CHECK(settings.fps_limit == 0);
  CHECK(settings.render_scale_pct == 100);
  CHECK(settings.vsync == true);
  CHECK(settings.touch_controls == true);
  CHECK(settings.performance_hint == true);
  CHECK(settings.gpu_profile == "auto");
  CHECK(settings.api == "vulkan");

  // An ordinary file.
  Write("fps_counter = false\nfps_limit = 30\nrender_scale = 85\nvsync = off\n"
        "touch_controls = no\nperformance_hint = false\ngpu_profile = mali\napi = vulkan\n");
  settings = minininjas::settings::Load();
  CHECK(settings.fps_counter == false);
  CHECK(settings.fps_limit == 30);
  CHECK(settings.render_scale_pct == 85);
  CHECK(settings.vsync == false);
  CHECK(settings.touch_controls == false);
  CHECK(settings.performance_hint == false);
  CHECK(settings.gpu_profile == "mali");

  // A malformed line is skipped, the rest of the file is still read.
  Write("this line has no equals sign\n"
        "fps_limit = not a number\n"
        "# a comment\n"
        "; another comment\n"
        "fps_counter = yes\n"
        "unknown_key = 42\n"
        "render_scale = 80\n");
  settings = minininjas::settings::Load();
  CHECK(settings.fps_limit == 0);          // the bad value leaves the default alone
  CHECK(settings.fps_counter == true);     // "yes" is understood
  CHECK(settings.render_scale_pct == 85);  // 80 falls into the 85 step
  CHECK(settings.gpu_profile == "auto");   // the unknown key changed nothing

  // Values are clamped to what the port can actually apply.
  Write("fps_limit = 45\nrender_scale = 50\n");
  settings = minininjas::settings::Load();
  CHECK(settings.fps_limit == 60);
  CHECK(settings.render_scale_pct == 100);  // below the lowest supported step

  // A file that was cut in half must not stop the game from starting.
  Write("fps_limit = 30\nrender_sc");
  settings = minininjas::settings::Load();
  CHECK(settings.fps_limit == 30);
  CHECK(settings.render_scale_pct == 100);

  // Round trip through the file.
  Write("");
  minininjas::settings::Settings written;
  written.fps_counter = false;
  written.fps_limit = 60;
  written.render_scale_pct = 75;
  written.vsync = false;
  written.touch_controls = false;
  written.performance_hint = false;
  written.gpu_profile = "helio";
  written.api = "vulkan";
  CHECK(minininjas::settings::Save(written));
  settings = minininjas::settings::Load();
  CHECK(settings.fps_counter == false);
  CHECK(settings.fps_limit == 60);
  CHECK(settings.render_scale_pct == 75);
  CHECK(settings.vsync == false);
  CHECK(settings.touch_controls == false);
  CHECK(settings.performance_hint == false);
  CHECK(settings.gpu_profile == "helio");

  // Single key access, which is how the in-game menu changes the frame rate.
  CHECK(minininjas::settings::SetKey("fps_limit", "30"));
  CHECK(minininjas::settings::GetKey("fps_limit") == "30");
  CHECK(minininjas::settings::SetKey("fps_limit", "45"));
  CHECK(minininjas::settings::GetKey("fps_limit") == "60");
  CHECK(minininjas::settings::SetKey("gpu_profile", "nonsense") == false);
  CHECK(minininjas::settings::GetKey("gpu_profile") == "helio");  // unchanged
  CHECK(minininjas::settings::SetKey("unknown", "1") == false);
  CHECK(minininjas::settings::GetKey("unknown").empty());

  if (failures == 0) {
    std::printf("settings: all checks passed\n");
    return 0;
  }
  std::printf("settings: %d check(s) failed\n", failures);
  return 1;
}
