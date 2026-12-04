// Mini Ninjas — Android port of the Xbox 360 recompilation.
//
// Ported from infriker/mini-ninjas-nx (Nintendo Switch, deko3d). Android uses
// the ReXGlue Vulkan backend (rexgpu-xenos) instead of deko3d, so everything
// Switch-specific is gone here and the paths come from the Java launcher.
//
// What the app itself still does (the parts that are about the game, not the
// platform):
//   * pushes the port's cvars before the runtime is built;
//   * points the runtime at the game folder the user picked in the launcher;
//   * applies the full-frame render-mode patch, which turns the original four
//     320x720 strips into one 1280x720 region (see minininjas_full_frame.h).
//
// Everything else (command ring, shaders, MSAA targets) belongs to the SDK.

#pragma once

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/memory.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>

#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>

#include "minininjas_full_frame.h"

// A smoke build has no generated code: no native hooks and no guest memory to
// patch. The app still runs, so the launcher and the native stack are
// exercised end to end.
#ifdef MINININJAS_FULL_BUILD
#include "minininjas_native.h"
REXCVAR_DECLARE(bool, minininjas_native_ramp);
REXCVAR_DECLARE(bool, minininjas_worker_wait);
REXCVAR_DECLARE(bool, minininjas_local_regs);
#endif

namespace minininjas::android {

// Set by the Java launcher through JNI before the runtime starts:
//   * game root: a POSIX directory that already holds default.xex, scenes/,
//     movies/ and the rest. The launcher either imports the disc once or mounts
//     it in place, but by the time we get here it is a normal folder.
//   * shader library: minininjas_shaders.dslib, built from the user's own disc
//     by the port's shader tooling (not distributed).
void SetGameRoot(const std::string& path);
void SetShaderLibrary(const std::string& path);

const std::string& GetGameRoot();
const std::string& GetShaderLibrary();

}  // namespace minininjas::android

class MiniNinjasApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<MiniNinjasApp>(new MiniNinjasApp(ctx, "minininjas", PPCImageConfig));
  }

 protected:
  // The port has no debug/service overlays: the Switch release removed them and
  // they would only add work per frame on a phone.
  bool EnableBuiltinOverlays() const override { return false; }

  void OnPostInitLogging() override { rex::SetAllLevels(spdlog::level::warn); }

  void OnPreSetup(rex::RuntimeConfig& config) override {
#ifdef MINININJAS_FULL_BUILD
    minininjas::cpu::EnableNativeRamp(REXCVAR_GET(minininjas_native_ramp));
    minininjas::cpu::EnableWorkerWait(REXCVAR_GET(minininjas_worker_wait));
    minininjas::cpu::local_registers_enabled = REXCVAR_GET(minininjas_local_regs);
#endif

    // Name the GPU plugin before ReXApp's own LoadGpuPlugin() runs: it reads
    // config.gpu_plugin right after this call. ReXApp only loads a plugin when
    // config.graphics is still empty, and it is: the Switch port built a
    // graphics system by hand, this one uses rexgpu-xenos (Vulkan).
    config.gpu_plugin = "xenos";
  }

  void OnConfigurePaths(rex::PathConfig& paths) override {
    // The launcher hands us the folder it imported the user's disc into.
    // Without it (a debug run started through `am start`) the SDK default
    // applies, which on Android is <files>/game.
    const auto& game_root = minininjas::android::GetGameRoot();
    if (!game_root.empty()) {
      paths.game_data_root = std::filesystem::path(game_root);
    }
    // user_data_root/cache_root come from GetUserFolder(), which resolves to
    // REX_APP_FOLDER (the app's private files dir) on Android. Nothing to do.
  }

  void OnPostLoadXexImage() override {
#ifndef MINININJAS_FULL_BUILD
    // No image was loaded: there is nothing to patch.
    return;
#else
    // The render-mode table lives at a fixed guest address. Patching it changes
    // how the game sizes its colour/depth surfaces (one full-frame region
    // instead of four strips). A different executable revision fails here
    // instead of silently rendering four squashed quarters.
    auto* mode =
        runtime()->memory()->TranslateVirtual<uint8_t*>(minininjas::full_frame::kModeAddress);
    const auto result =
        minininjas::full_frame::PatchMode({mode, minininjas::full_frame::kModeBytes});
    if (result == minininjas::full_frame::PatchResult::UnexpectedImage) {
      REXLOG_ERROR(
          "[full-frame] Unsupported render-mode table at 826A3F60; no game data changed");
      throw std::runtime_error("Mini Ninjas full-frame mode signature mismatch");
    }
    REXLOG_INFO("[full-frame] render mode: {}",
                result == minininjas::full_frame::PatchResult::Applied ? "patched (single region)"
                                                                       : "already applied");
#endif
  }
};
