// Frame rate limiter.
//
// The game decides how fast it produces frames; the port decides how many of
// them are shown. On a phone that matters twice: a 30 fps cap on a 120 Hz
// panel saves the battery the compositor would otherwise spend on frames
// nobody sees, and a cap keeps the game from fighting the display's own
// pacing, which shows up as uneven frame times.
//
// The limiter is called from the guest's present path, right after the guest
// swapped its frame and before the presenter puts it on screen. Sleeping
// there delays the whole guest, so the game slows down instead of the
// picture stuttering.
//
// This replaces an earlier header-only class of the same name that nothing
// included: the file existed as a "ready made solution" and was never
// connected to anything, so the port had no frame limit at all.

#pragma once

#include <cstdint>

namespace minininjas::limiter {

// Frames per second the port is allowed to present. 0 means "as fast as the
// device manages", which is the default: the display's own pacing decides.
void SetLimit(int fps);

// The limit currently in effect.
int Limit();

// Called once per presented guest frame, on the thread that produced it.
// Blocks until the next frame is allowed to be shown. Returns how long it
// actually waited, in nanoseconds: the frame budget report needs to know how
// much of the frame was the port's own doing and how much was the game's.
int64_t WaitForFrame();

}  // namespace minininjas::limiter
