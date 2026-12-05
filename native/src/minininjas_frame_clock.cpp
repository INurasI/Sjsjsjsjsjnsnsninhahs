// The guest frame clock.
//
// The SDK has no per-presented-guest-frame callback, and counting repaints of
// the UI thread would report the window's rate rather than the game's. So
// sdk/src/graphics/vulkan/command_processor.cpp calls a weak symbol right before
// it hands a swapped frame to the presenter, and this file provides it.
//
// Weak means the SDK still links and runs without it: every other title, and
// the SDK built on its own, simply leave the symbol null and the hook call is
// skipped. Only this port defines it, so only this port gets a frame counter.
//
// The same hook is where the frame limiter lives: the game decides how fast
// it produces frames, the port decides how many of them are shown.

#include "minininjas_frame_limiter.h"
#include "minininjas_gamepad.h"

extern "C" void rex_guest_frame_presented_hook() {
  minininjas::gamepad::UpdateFrameClock();
  minininjas::limiter::WaitForFrame();
}
