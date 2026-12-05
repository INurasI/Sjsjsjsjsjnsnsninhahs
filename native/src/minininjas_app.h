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
#include <rex/system/xthread.h>

#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>

#include "minininjas_fps_counter.h"
#include "minininjas_frame_limiter.h"
#include "minininjas_full_frame.h"
#include "minininjas_gamepad.h"
#include "minininjas_gpu.h"
#include "minininjas_performance_hint.h"
#include "minininjas_profiles.h"
#include "minininjas_settings.h"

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

  void OnPostInitLogging() override { rex::SetAllLevels(spdlog::level::info); }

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
#ifdef MINININJAS_FULL_BUILD
    minininjas::cpu::EnableNativeRamp(REXCVAR_GET(minininjas_native_ramp));
    minininjas::cpu::EnableWorkerWait(REXCVAR_GET(minininjas_worker_wait));
    minininjas::cpu::local_registers_enabled = REXCVAR_GET(minininjas_local_regs);
#endif

    // The launcher wrote the settings file before it started the game, so
    // this is the first moment the port knows what the player asked for.
    const auto settings = minininjas::settings::Load();
    minininjas::settings::SetCurrent(settings);
    minininjas::ui::SetFpsCounterVisible(settings.fps_counter);
    minininjas::limiter::SetLimit(settings.fps_limit);
    // The profile has to be applied before the runtime is built: the
    // presenter picks its present mode when it creates the swapchain, and
    // the GPU plugin reads the texture cache limits when it is loaded.
    minininjas::profiles::Apply(settings);
    REXLOG_INFO("[settings] fps_limit={} render_scale={}% vsync={} profile={} gpu={}",
                settings.fps_limit, settings.render_scale_pct, settings.vsync ? "on" : "off",
                minininjas::profiles::Effective(settings), minininjas::gpu::Describe());

    // The frame budget the system should plan for. Without a limit the game
    // is allowed to run as fast as it can, so the budget is a normal frame
    // (60 Hz); a limit of 30 asks for twice as much time per frame, which is
    // what the system needs to hear to keep the big cores awake.
    if (settings.performance_hint) {
      const int64_t target = settings.fps_limit > 0
                                 ? 1'000'000'000LL / settings.fps_limit
                                 : 1'000'000'000LL / 60;
      minininjas::hint::SetTargetFrameNanos(target);
    } else {
      minininjas::hint::SetTargetFrameNanos(0);
    }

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

  // The guest's main thread carries the game's own work: it is the thread
  // the performance hint has to name, or the system boosts the wrong one.
  void OnPostLaunchModule(rex::system::XThread* thread) override {
    if (!thread) {
      return;
    }
    auto* native = thread->thread();
    if (!native) {
      return;
    }
    // On Android a pthread handle is the thread's id, which is what the
    // performance hint wants.
    const auto handle = native->native_handle();
    minininjas::hint::AddThread(static_cast<int>(reinterpret_cast<intptr_t>(handle)));
  }

  void OnPostLoadXexImage() override {
#ifndef MINININJAS_FULL_BUILD
    // No image was loaded: there is nothing to patch.
    return;
#else
    // The render-mode table lives at a fixed guest address. Patching it changes
    // how the game sizes its colour/depth surfaces (one full-frame region
    // instead of four strips) and, when the player asked for a lower
    // resolution, how large those surfaces are. A different executable revision
    // fails here instead of silently rendering four squashed quarters.
    const auto percent = minininjas::settings::Current().render_scale_pct;
    const auto size = minininjas::full_frame::ScaledSize(percent);
    auto* mode =
        runtime()->memory()->TranslateVirtual<uint8_t*>(minininjas::full_frame::kModeAddress);
    const auto result = minininjas::full_frame::PatchMode(
        {mode, minininjas::full_frame::kModeBytes}, size.width, size.height);
    if (result == minininjas::full_frame::PatchResult::UnexpectedImage) {
      // The table is not the one this port knows. Writing over it would
      // corrupt the game's render setup, and a black screen is a much worse
      // answer than the game's own four-strip layout, so the game is left
      // alone and runs at its own resolution. This is a warning, not a fatal
      // error: the player gets a game, and the log says what happened.
      minininjas::full_frame::SetStatus(
          "render-mode table not recognised - the game keeps its own layout");
      REXLOG_ERROR(
          "[full-frame] Unsupported render-mode table at 826A3F60; no game data changed");
      return;
    }
    minininjas::full_frame::SetStatus("single region, " + std::to_string(size.width) + "x" +
                                       std::to_string(size.height));
    REXLOG_INFO("[full-frame] render mode: {} ({}x{})",
                result == minininjas::full_frame::PatchResult::Applied ? "patched (single region)"
                                                                       : "already applied",
                size.width, size.height);
#endif
  }
};
