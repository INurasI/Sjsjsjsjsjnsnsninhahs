#pragma once

#include <cstdint>

// Bridge between the Android on-screen gamepad and the SDK's synthetic touch
// controller. The Java overlay owns layout, hit-testing and gestures; this side
// owns the Xbox 360 button bits and keeps a copy of what the game receives.

namespace minininjas::gamepad {

// XInput button bits, matching X_INPUT_GAMEPAD_BUTTON in the SDK.
// A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000: on an Xbox pad A is the
// bottom button and B the right one, which is what the overlay draws.
constexpr uint16_t kDpadUp = 0x0001;
constexpr uint16_t kDpadDown = 0x0002;
constexpr uint16_t kDpadLeft = 0x0004;
constexpr uint16_t kDpadRight = 0x0008;
constexpr uint16_t kStart = 0x0010;
constexpr uint16_t kBack = 0x0020;
constexpr uint16_t kLeftThumb = 0x0040;
constexpr uint16_t kRightThumb = 0x0080;
constexpr uint16_t kLeftShoulder = 0x0100;
constexpr uint16_t kRightShoulder = 0x0200;
constexpr uint16_t kGuide = 0x0400;
constexpr uint16_t kA = 0x1000;
constexpr uint16_t kB = 0x2000;
constexpr uint16_t kX = 0x4000;
constexpr uint16_t kY = 0x8000;

// Stick and trigger ranges in Xbox 360 units.
constexpr int16_t kStickMin = -32768;
constexpr int16_t kStickMax = 32767;
constexpr uint8_t kTriggerMax = 255;

// Pushes a complete pad state to the SDK. Sticks are already in guest units;
// the overlay converts from screen pixels. Any call while the pad is
// disconnected is ignored by the guest, but is still stored so the overlay can
// draw an accurate picture.
void SetTouchState(uint16_t buttons, int16_t left_x, int16_t left_y, int16_t right_x,
                   int16_t right_y, uint8_t left_trigger, uint8_t right_trigger);

void Connect(bool connected);
bool IsConnected();

// There is no rumble here on purpose. The SDK ignores vibration for the
// touch controller (sdl_input_driver.cpp returns early for it), and an
// XInput vibration holds until the guest changes it: mapping that onto the
// phone's vibrator would leave the device buzzing for as long as the game
// felt like it. A physical controller does rumble - that goes through SDL's
// own path, which is why the manifest asks for the VIBRATE permission.

struct FrameClock {
  double frame_ms = 0.0;
  double fps = 0.0;
  uint64_t frame_count = 0;
};

// Called by the render loop once per presented frame.
void UpdateFrameClock();

// Called by the overlay once per UI frame to draw the FPS counter.
FrameClock SampleFrameClock();

}  // namespace minininjas::gamepad
