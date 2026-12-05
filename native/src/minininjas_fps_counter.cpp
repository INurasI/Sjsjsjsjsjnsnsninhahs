#include "minininjas_fps_counter.h"

#include <cstdio>

#include <imgui.h>

#include "minininjas_gamepad.h"

namespace minininjas::ui {
namespace {
// The dialog instance belongs to the drawer, which owns it and deletes it
// when it closes. Nothing outside the app has a pointer to it, so the
// visibility lives here where the JNI bridge can reach it.
std::atomic<bool> g_visible{true};
}  // namespace

void SetFpsCounterVisible(bool visible) { g_visible.store(visible, std::memory_order_relaxed); }

bool FpsCounterVisible() { return g_visible.load(std::memory_order_relaxed); }

FpsCounter::FpsCounter(rex::ui::ImGuiDrawer* drawer) : rex::ui::ImGuiDialog(drawer) {}

void FpsCounter::OnDraw(ImGuiIO& io) {
  if (!FpsCounterVisible()) {
    return;
  }

  // The frame clock is advanced by the game's own present path, so this number
  // is what the guest is actually producing, not an arbitrary UI rate.
  const auto clock = minininjas::gamepad::SampleFrameClock();
  if (clock.frame_ms > 0.0) {
    // Exponential average over roughly ten frames: readable, but still reacts
    // within a fraction of a second when the game starts to struggle.
    smoothed_ms_ = smoothed_ms_ <= 0.0 ? clock.frame_ms
                                       : smoothed_ms_ * 0.9 + clock.frame_ms * 0.1;
  }
  last_frame_count_ = clock.frame_count;

  const double fps = smoothed_ms_ > 0.0 ? 1000.0 / smoothed_ms_ : 0.0;

  // Top left, inset so it does not sit under a notch or a rounded corner. The
  // window is fixed: no title bar, no resize grip, no padding, so it reads as a
  // heads-up digit rather than a floating window.
  const float margin = 12.0f * (io.DisplayFramebufferScale.x > 0.0f ? io.DisplayFramebufferScale.x
                                                                   : 1.0f);
  ImGui::SetNextWindowPos(ImVec2(margin, margin), ImGuiCond_Always);
  const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                                 ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing |
                                 ImGuiWindowFlags_NoBringToFrontOnFocus |
                                 ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_AlwaysAutoResize;

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 2.0f));
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.45f));
  if (ImGui::Begin("##minininjas_fps", nullptr, flags)) {
    // Colour by how far from 30 the figure is: green at 30 and above, amber
    // below that, red when the game is clearly hitching.
    const ImVec4 colour = fps >= 29.0   ? ImVec4(0.45f, 1.0f, 0.45f, 1.0f)
                          : fps >= 20.0 ? ImVec4(1.0f, 0.85f, 0.3f, 1.0f)
                                        : ImVec4(1.0f, 0.45f, 0.4f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, colour);
    ImGui::Text("%.0f FPS", fps);
    ImGui::PopStyleColor();
  }
  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
}

}  // namespace minininjas::ui
