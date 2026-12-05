// FPS counter drawn over the game.
//
// ImGui is the only text renderer the port already has, so the counter is a
// dialog that draws nothing but a number in a corner. It is registered once and
// stays for the lifetime of the app: unlike the SDK's debug overlay it has no
// keybind, because a phone has no F3. The Java overlay toggles it instead.
//
// Why not the SDK's DebugOverlayDialog: it draws a full panel and requires
// the guest stats provider to be wired up. On a phone that panel covers the
// game. This is deliberately one small line of text.

#pragma once

#include <atomic>

#include <rex/ui/imgui_dialog.h>

namespace minininjas::ui {

// The counter's visibility, for callers that have no pointer to the dialog:
// the JNI bridge and the settings screen. The dialog instance is owned by
// the drawer, so a global flag is the only way to reach it from outside.
void SetFpsCounterVisible(bool visible);
bool FpsCounterVisible();

class FpsCounter : public rex::ui::ImGuiDialog {
 public:
  explicit FpsCounter(rex::ui::ImGuiDrawer* drawer);

  // Safe to call from the Java thread; the dialog reads it on the render thread.
  void set_visible(bool visible) { SetFpsCounterVisible(visible); }
  bool visible() const { return FpsCounterVisible(); }

 protected:
  void OnDraw(ImGuiIO& io) override;

 private:
  // Smoothed so a number that changes every frame is still readable.
  double smoothed_ms_ = 0.0;
  uint64_t last_frame_count_ = 0;
};

}  // namespace minininjas::ui
