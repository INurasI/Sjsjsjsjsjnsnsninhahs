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

#include <cstdlib>
#include <string>

#include <jni.h>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "minininjas_app.h"
#include "minininjas_crash_log.h"
#include "minininjas_gamepad.h"

REXCVAR_DEFINE_INT32(minininjas_fps_limit, 30, "MiniNinjas",
                     "Guest frame-rate target: 30, 60, or 0 for uncapped (restart required)")
    .range(0, 240);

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

// Called from Java before the SDK installs its own handlers (see AppLog.start).
JNIEXPORT void JNICALL Java_com_minininjas_android_MiniNinjasNative_installCrashLog(
    JNIEnv* env, jclass, jstring dir) {
  minininjas::android::InstallNativeCrashLog(minininjas::android::FromJavaString(env, dir));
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

}  // extern "C"

REX_DEFINE_APP(minininjas, MiniNinjasApp::Create)
