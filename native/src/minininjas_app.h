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

#include "minininjas_fps_counter.h"
#include "minininjas_frame_pacing.h"
#include "minininjas_full_frame.h"
#include "minininjas_gamepad.h"

// A smoke build has no generated code: no native hooks and no guest memory to
// patch. The app still runs, so the launcher and the native stack are
// exercised end to end.
REXCVAR_DECLARE(int32_t, minininjas_fps_limit);
#ifdef MINININJAS_FULL_BUILD
#include "minininjas_native.h"
REXCVAR_DECLARE(bool, minininjas_native_ramp);
REXCVAR_DECLARE(bool, minininjas_worker_wait);
// SDK cvar (sdk/src/ui/vulkan/vulkan_device.cpp).
REXCVAR_DECLARE(bool, vulkan_require_fill_mode_non_solid);
REXCVAR_DECLARE(bool, minininjas_local_regs);
#endif

namespace minininjas::android {

// Set by the Java launcher through JNI before the runtime starts:
//   * game root: a POSIX directory that already holds default.xex, scenes/,
//     movies/ and the rest. The launcher either imports the disc once or mounts
//     it in place, but by the time we get here it is a normal folder.
// No shader library is passed in: the Vulkan backend translates the game's
// Xenos microcode to SPIR-V while creating pipelines, so the Switch port's
// prebuilt minininjas_shaders.dslib is not used here (ADR-014).
void SetGameRoot(const std::string& path);

const std::string& GetGameRoot();

}  // namespace minininjas::android

class MiniNinjasApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<MiniNinjasApp>(new MiniNinjasApp(ctx, "minininjas", PPCImageConfig));
  }

 protected:
  // No achievement overlay: the Switch release removed it, and on a phone it
  // would only add per-frame work. The SDK disables an overlay by having its
  // factory return nullptr -- there is no On/Off flag to override.
  std::unique_ptr<rex::ui::ImGuiDialog> CreateAchievementsOverlay() override {
    return nullptr;
  }

  void OnPostInitLogging() override { rex::SetAllLevels(spdlog::level::warn); }

  // The overlay and the counter both live for the whole session, so they are
  // created once here rather than toggled by a keybind: a phone has no F3.
  void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {
    if (!drawer) {
      return;
    }
    fps_counter_ = new minininjas::ui::FpsCounter(drawer);
    drawer->AddDialog(fps_counter_);

    // The touch pad exists on Android only. Connecting it here keeps the Java
    // overlay's lifetime tied to the app's rather than to an Activity restart.
    minininjas::gamepad::Connect(true);
  }


  void OnPreSetup(rex::RuntimeConfig& config) override {
    // Before any guest thread exists, so they all inherit the big-core mask.
    minininjas::pacing::ApplyBigCoreAffinity();
    minininjas::pacing::Configure(REXCVAR_GET(minininjas_fps_limit));
    // The SDK requires fillModeNonSolid by default and refuses the device without it.
    // Mali-G57 (Helio/Mali mid-range) lacks it, so the game exited at Vulkan setup
    // ("Couldn't choose a compatible Vulkan physical device", log from run on TECNO KL4).
    // Off, line/point polygon modes fall back to solid fill, as the SDK documents.
    REXCVAR_SET(vulkan_require_fill_mode_non_solid, false);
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

  // Owned by the drawer after AddDialog(): the dialog deletes itself when it
  // closes, and the drawer drops its pointer first, so this must not be a
  // unique_ptr. It is created once and never closed from here.
  minininjas::ui::FpsCounter* fps_counter_ = nullptr;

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
