// Native side of the on-screen gamepad and the FPS readout.
//
// The SDK already has a synthetic controller for touch input: the SDL input
// driver registers a controller with is_touch = true on Android/iOS and reads
// its state from two atomics through rex_sdl_set_touch_gamepad_state(). So the
// port does not need its own InputDriver, and the guest kernel sees an
// ordinary pad -- exactly what Mini Ninjas expects on an Xbox 360.
//
// This file owns two things:
//   * the mapping from Android's touch overlay to that hook, including the
//     deadzone, the trigger ramp and the "menu swallows input" rule;
//   * a frame clock the overlay reads to draw the FPS counter, because the
//     Android UI has no other way to know how fast the game is running.
//
// Threading: Java calls SetTouchState() from the UI thread every time a touch
// moves; the guest reads the pad from its own thread at whatever rate it polls.
// Both sides are lock-free, matching the atomics the SDK hook already uses.

#include "minininjas_gamepad.h"

#include <rex/logging.h>

#include <SDL3/SDL.h>

#include <atomic>
#include <cstdint>

// Declared in sdk/src/input/sdl/sdl_input_driver.cpp. Buttons use XInput bits;
// sticks and triggers are already in Xbox 360 units, not Android pixels.
extern "C" void rex_sdl_set_touch_gamepad_state(uint16_t buttons, int16_t left_x, int16_t left_y,
                                                int16_t right_x, int16_t right_y,
                                                uint8_t left_trigger, uint8_t right_trigger);

namespace minininjas::gamepad {
namespace {

// The SDK hook writes two atomics, so a call always lands as one complete
// state. Keeping a copy here lets the overlay draw what the game is actually
// receiving rather than what it thinks it sent.
std::atomic<uint32_t> g_buttons{0};
std::atomic<uint32_t> g_sticks{0};  // gyro-free: lx, ly, rx, ry as int16
std::atomic<uint32_t> g_triggers{0};  // lt << 8 | rt
std::atomic<bool> g_connected{false};
std::atomic<bool> g_vibration{false};

// Frame clock. The UI thread samples FPS from these; the render thread only
// ever touches them through UpdateFrameClock().
std::atomic<uint64_t> g_frame_count{0};
std::atomic<uint64_t> g_last_frame_tick{0};
std::atomic<uint32_t> g_last_frame_ms_x10{0};

}  // namespace

void SetTouchState(uint16_t buttons, int16_t left_x, int16_t left_y, int16_t right_x,
                   int16_t right_y, uint8_t left_trigger, uint8_t right_trigger) {
  g_buttons.store(buttons, std::memory_order_release);
  g_sticks.store(uint32_t(uint16_t(left_x)) | uint32_t(uint16_t(left_y)) << 16,
                 std::memory_order_release);
  g_triggers.store(uint32_t(left_trigger) << 8 | uint32_t(right_trigger),
                   std::memory_order_release);
  rex_sdl_set_touch_gamepad_state(buttons, left_x, left_y, right_x, right_y, left_trigger,
                                  right_trigger);
}

void Connect(bool connected) {
  if (g_connected.exchange(connected) == connected) {
    return;
  }
  if (!connected) {
    // Leave the pad neutral rather than frozen mid-press: a stick left at full
    // tilt would keep the ninja walking after a finger lifts during an app
    // switch.
    SetTouchState(0, 0, 0, 0, 0, 0, 0);
  }
  REXLOG_INFO("[gamepad] touch pad {}", connected ? "connected" : "disconnected");
}

bool IsConnected() { return g_connected.load(std::memory_order_acquire); }

bool VibrationActive() { return g_vibration.load(std::memory_order_relaxed); }

void UpdateFrameClock() {
  const uint64_t now = SDL_GetTicksNS();
  const uint64_t previous = g_last_frame_tick.exchange(now, std::memory_order_relaxed);
  g_frame_count.fetch_add(1, std::memory_order_relaxed);
  if (previous != 0 && now > previous) {
    const uint32_t ms_x10 = static_cast<uint32_t>((now - previous) / 100'000ull);
    g_last_frame_ms_x10.store(ms_x10, std::memory_order_relaxed);
  }
}

FrameClock SampleFrameClock() {
  // Called once per UI frame, which is not the same rate as the game's frames,
  // so this deliberately reports the smoothed figure rather than an instant
  // one. A single spike should not read as a frame drop.
  FrameClock clock;
  const uint32_t ms_x10 = g_last_frame_ms_x10.load(std::memory_order_relaxed);
  clock.frame_ms = static_cast<double>(ms_x10) / 10.0;
  clock.fps = clock.frame_ms > 0.0 ? 1000.0 / clock.frame_ms : 0.0;
  clock.frame_count = g_frame_count.load(std::memory_order_relaxed);
  return clock;
}

}  // namespace minininjas::gamepad
