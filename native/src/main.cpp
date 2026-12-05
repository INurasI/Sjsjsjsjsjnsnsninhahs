// Mini Ninjas — Android port of the Xbox 360 recompilation.
//
// Entry point and JNI bridge.
//
// The generated header brings in the recompiled game (or, in a smoke build
// without default.xex, a stub image). REX_DEFINE_APP registers the application
// under the identifier the SDL entry point looks up; the identifier must match
// REX_ANDROID_APP_ID in native/CMakeLists.txt.
//
// Everything the Java launcher knows -- where the imported game tree lives and
// which folder belongs to the app -- arrives through the MiniNinjasNative.set*
// natives below before SDL_main runs. No shader library is passed: the Vulkan
// backend translates the game's Xenos microcode to SPIR-V at run time, so the
// Switch port's prebuilt .dslib is not used on Android (ADR-014). Environment
// variables are accepted as well so a plain `adb shell am start` debug run works
// without the launcher.

#include "minininjas_init.h"

#include <atomic>
#include <cstdlib>
#include <string>
#include <thread>

#include <jni.h>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "minininjas_app.h"
#include "minininjas_fps_counter.h"
#include "minininjas_frame_limiter.h"
#include "minininjas_full_frame.h"
#include "minininjas_gamepad.h"
#include "minininjas_gpu.h"
#include "minininjas_performance_hint.h"
#include "minininjas_profiles.h"
#include "minininjas_settings.h"

#ifdef MINININJAS_FULL_BUILD
REXCVAR_DEFINE_BOOL(minininjas_native_ramp, false, "MiniNinjas",
                    "Enable experimental native VMX scale-and-add");
REXCVAR_DEFINE_BOOL(minininjas_worker_wait, true, "MiniNinjas",
                    "Wake audio workers when their guest barrier completes (restart required)");
REXCVAR_DEFINE_BOOL(minininjas_local_regs, true, "MiniNinjas",
                    "Keep guest registers in host locals in hot game functions (restart required)");
#endif

namespace minininjas::android {
namespace {
std::string g_game_root;

const char* EnvOrEmpty(const char* name) {
  const char* value = std::getenv(name);
  return value ? value : "";
}
}  // namespace

void SetGameRoot(const std::string& path) { g_game_root = path; }

const std::string& GetGameRoot() {
  if (g_game_root.empty()) {
    g_game_root = EnvOrEmpty("MINININJAS_GAME_ROOT");
  }
  return g_game_root;
}

bool FullBuild() {
#ifdef MINININJAS_FULL_BUILD
  return true;
#else
  return false;
#endif
}

namespace {
// JNI returns a local reference that dies with the frame; everything below is
// converted before returning, so jstring handling is all in one place.
std::string FromJavaString(JNIEnv* env, jstring value) {
  if (!value) {
    return {};
  }
  const char* utf8 = env->GetStringUTFChars(value, nullptr);
  if (!utf8) {
    return {};
  }
  std::string result(utf8);
  env->ReleaseStringUTFChars(value, utf8);
  return result;
}
}  // namespace
}  // namespace minininjas::android

extern "C" {

// Package com.minininjas.android, class MiniNinjasNative.
JNIEXPORT void JNICALL Java_com_minininjas_android_MiniNinjasNative_setGameRoot(JNIEnv* env,
                                                                              jclass,
                                                                              jstring path) {
  minininjas::android::SetGameRoot(minininjas::android::FromJavaString(env, path));
}

JNIEXPORT void JNICALL Java_com_minininjas_android_MiniNinjasNative_setAppFolder(JNIEnv* env,
                                                                               jclass,
                                                                               jstring path) {
  // The SDK's filesystem layer reads REX_APP_FOLDER from the environment (see
  // filesystem_posix.cpp); exporting it from native code means the launcher
  // does not need android.system.Os.setenv, which some ROMs restrict.
  const std::string value = minininjas::android::FromJavaString(env, path);
  if (!value.empty()) {
    setenv("REX_APP_FOLDER", value.c_str(), 1);
    setenv("REX_ANDROID_FILES_DIR", value.c_str(), 1);
  }
}

JNIEXPORT jboolean JNICALL Java_com_minininjas_android_MiniNinjasNative_isFullBuild(JNIEnv*,
                                                                                   jclass) {
  return minininjas::android::FullBuild() ? JNI_TRUE : JNI_FALSE;
}

// --- On-screen gamepad -----------------------------------------------------
//
// The overlay sends one call per touch event with the whole pad state, not diffs:
// a dropped or reordered event then cannot leave a button stuck down. Button
// bits and stick units are the guest's own (XInput), so the Java side only has
// to decide which of its buttons is pressed and how far a thumb has moved.

JNIEXPORT void JNICALL Java_com_minininjas_android_MiniNinjasNative_setTouchPadState(
    JNIEnv*, jclass, jint buttons, jint left_x, jint left_y, jint right_x, jint right_y,
    jint left_trigger, jint right_trigger) {
  minininjas::gamepad::SetTouchState(
      static_cast<uint16_t>(buttons), static_cast<int16_t>(left_x), static_cast<int16_t>(left_y),
      static_cast<int16_t>(right_x), static_cast<int16_t>(right_y),
      static_cast<uint8_t>(left_trigger), static_cast<uint8_t>(right_trigger));
}

JNIEXPORT void JNICALL Java_com_minininjas_android_MiniNinjasNative_setTouchPadConnected(
    JNIEnv*, jclass, jboolean connected) {
  minininjas::gamepad::Connect(connected == JNI_TRUE);
}

JNIEXPORT jboolean JNICALL Java_com_minininjas_android_MiniNinjasNative_isTouchPadConnected(
    JNIEnv*, jclass) {
  return minininjas::gamepad::IsConnected() ? JNI_TRUE : JNI_FALSE;
}

// Returns milliseconds*10 for the last frame, which avoids sending a double
// across JNI for a value the overlay only displays.
JNIEXPORT jint JNICALL Java_com_minininjas_android_MiniNinjasNative_lastFrameMsX10(JNIEnv*,
                                                                                    jclass) {
  const auto clock = minininjas::gamepad::SampleFrameClock();
  return static_cast<jint>(clock.frame_ms * 10.0 + 0.5);
}

// Frame count since launch: the overlay uses the difference between two samples
// to notice a stalled game rather than trusting the timing alone.
JNIEXPORT jlong JNICALL Java_com_minininjas_android_MiniNinjasNative_frameCount(JNIEnv*, jclass) {
  return static_cast<jlong>(minininjas::gamepad::SampleFrameClock().frame_count);
}

// --- Settings -------------------------------------------------------------
//
// The launcher owns the settings screen and writes the settings file; the
// port reads it at startup. The calls below are the live half of that: the
// settings screen can change the frame limit and the counter while the game
// runs, and the game can ask what the current values are.

JNIEXPORT void JNICALL Java_com_minininjas_android_MiniNinjasNative_setSettingsDirectory(
    JNIEnv* env, jclass, jstring path) {
  minininjas::settings::SetDirectory(minininjas::android::FromJavaString(env, path));
}

JNIEXPORT jstring JNICALL Java_com_minininjas_android_MiniNinjasNative_getGpuInfo(JNIEnv* env,
                                                                                    jclass) {
  const auto description = minininjas::gpu::Describe();
  return env->NewStringUTF(description.c_str());
}

// The refresh rate of the display mode the game asked for. Only a
// diagnostic: the port does not change its behaviour because of it, but the
// player should be able to see whether the system gave the panel it was
// asked for.
namespace {
std::atomic<float> g_display_refresh_hz{0.0f};
}  // namespace

// Everything the player may want to know about the port on this device, one
// line per fact. The settings screen shows it: which GPU was found, how many
// CPU cores the app may use, what the render-mode patch did, and which
// settings are in effect. It is the first thing to ask for in a bug report.
JNIEXPORT jstring JNICALL Java_com_minininjas_android_MiniNinjasNative_getPortStatus(
    JNIEnv* env, jclass) {
  const auto settings = minininjas::settings::Current();
  std::string status;
  status += "GPU: " + minininjas::gpu::Describe() + "\n";
  status += "CPU cores: " + std::to_string(std::thread::hardware_concurrency()) + "\n";
  status += "Profile: " + minininjas::profiles::Effective(settings) + "\n";
  status += "Render mode: " + minininjas::full_frame::Status() + "\n";
  status += "Frame limit: " +
            (settings.fps_limit > 0 ? std::to_string(settings.fps_limit) + " FPS" : "unlimited") +
            "\n";
  status += "V-Sync: " + std::string(settings.vsync ? "on" : "off") + "\n";
  // The budget and the number of threads are what tell a player whether the
  // hint really reached the system: "on" alone does not say whether it is
  // hinting the thread that carries the frame.
  const auto budget = minininjas::hint::TargetNanos();
  status += "Frame budget: " +
            (budget > 0 ? std::to_string(static_cast<double>(budget) / 1e6) + " ms"
                        : std::string("none")) +
            "\n";
  status += "Performance hint: " + minininjas::hint::Status() + " (" +
            std::to_string(minininjas::hint::ThreadCount()) + " thread(s))";
  const float refresh = g_display_refresh_hz.load(std::memory_order_relaxed);
  status += "\nDisplay: " +
            (refresh > 0.0f ? std::to_string(static_cast<int>(refresh + 0.5f)) + " Hz"
                            : std::string("unknown"));
  return env->NewStringUTF(status.c_str());
}

JNIEXPORT jboolean JNICALL Java_com_minininjas_android_MiniNinjasNative_setSetting(
    JNIEnv* env, jclass, jstring key, jstring value) {
  const auto name = minininjas::android::FromJavaString(env, key);
  const auto text = minininjas::android::FromJavaString(env, value);
  if (!minininjas::settings::SetKey(name, text)) {
    return JNI_FALSE;
  }
  // Three settings can be applied without restarting the game.
  const auto settings = minininjas::settings::Current();
  minininjas::limiter::SetLimit(settings.fps_limit);
  minininjas::ui::SetFpsCounterVisible(settings.fps_counter);
  if (name == "performance_hint" || name == "fps_limit") {
    // The budget depends on both: a limit of 30 asks the system for twice
    // the time per frame, and the hint can be turned off while the game
    // runs.
    minininjas::hint::Configure(settings.performance_hint, settings.fps_limit);
  }
  return JNI_TRUE;
}

JNIEXPORT jstring JNICALL Java_com_minininjas_android_MiniNinjasNative_getSetting(JNIEnv* env,
                                                                                    jclass,
                                                                                    jstring key) {
  const auto name = minininjas::android::FromJavaString(env, key);
  const auto value = minininjas::settings::GetKey(name);
  return env->NewStringUTF(value.c_str());
}

JNIEXPORT void JNICALL Java_com_minininjas_android_MiniNinjasNative_setFpsLimit(JNIEnv*,
                                                                                  jclass,
                                                                                  jint fps) {
  minininjas::settings::SetKey("fps_limit", std::to_string(fps));
  const auto settings = minininjas::settings::Current();
  minininjas::limiter::SetLimit(settings.fps_limit);
  // The frame budget the system plans for follows the limit.
  minininjas::hint::Configure(settings.performance_hint, settings.fps_limit);
}

JNIEXPORT jint JNICALL Java_com_minininjas_android_MiniNinjasNative_getFpsLimit(JNIEnv*,
                                                                                 jclass) {
  return static_cast<jint>(minininjas::limiter::Limit());
}

JNIEXPORT void JNICALL Java_com_minininjas_android_MiniNinjasNative_setFpsCounterVisible(
    JNIEnv*, jclass, jboolean visible) {
  minininjas::settings::SetKey("fps_counter", visible == JNI_TRUE ? "true" : "false");
  minininjas::ui::SetFpsCounterVisible(visible == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_com_minininjas_android_MiniNinjasNative_setDisplayRefreshRate(
    JNIEnv*, jclass, jfloat hertz) {
  g_display_refresh_hz.store(hertz, std::memory_order_relaxed);
}

}  // extern "C"

REX_DEFINE_APP(minininjas, MiniNinjasApp::Create)
