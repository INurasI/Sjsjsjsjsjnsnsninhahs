// Mini Ninjas — Android port of the Xbox 360 recompilation.
//
// Entry point and JNI bridge.
//
// The generated header brings in the recompiled game (or, in a smoke build
// without default.xex, a stub image). REX_DEFINE_APP registers the application
// under the identifier the SDL entry point looks up; the identifier must match
// REX_ANDROID_APP_ID in native/CMakeLists.txt.
//
// Everything the Java launcher knows (where the imported game tree lives, which
// shader library to use) arrives through the MinininjasAndroid.set* natives
// below before SDL_main runs. Environment variables are accepted as well so a
// plain `adb shell am start` debug run works without the launcher.

#include "minininjas_init.h"

#include <cstdlib>
#include <string>

#include <jni.h>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "minininjas_app.h"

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
std::string g_shader_library;

const char* EnvOrEmpty(const char* name) {
  const char* value = std::getenv(name);
  return value ? value : "";
}
}  // namespace

void SetGameRoot(const std::string& path) { g_game_root = path; }
void SetShaderLibrary(const std::string& path) { g_shader_library = path; }

const std::string& GetGameRoot() {
  if (g_game_root.empty()) {
    g_game_root = EnvOrEmpty("MINININJAS_GAME_ROOT");
  }
  return g_game_root;
}

const std::string& GetShaderLibrary() {
  if (g_shader_library.empty()) {
    g_shader_library = EnvOrEmpty("MINININJAS_SHADERS");
  }
  return g_shader_library;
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

JNIEXPORT void JNICALL Java_com_minininjas_android_MiniNinjasNative_setShaderLibrary(
    JNIEnv* env, jclass, jstring path) {
  minininjas::android::SetShaderLibrary(minininjas::android::FromJavaString(env, path));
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

}  // extern "C"

REX_DEFINE_APP(minininjas, MiniNinjasApp::Create)
