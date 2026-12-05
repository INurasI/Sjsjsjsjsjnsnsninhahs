#pragma once

// Frame-rate target for the guest's swap. The target is a cvar
// (minininjas_fps_limit: 30, 60, or 0 = uncapped). The limiter is FrameLimiter
// from minininjas_frame_limiter.h. Mini Ninjas caps at 30 on Switch by design,
// so 30 is the default: a steady 30 beats a 45 that drops to 20.

namespace minininjas::pacing {

// Call once at startup, before guest threads are created. fps: 30, 60, or 0.
void Configure(int fps);

// Pins the calling thread and the threads it creates to the big and mid cores,
// which are found from cpuinfo_max_freq. Threads created later inherit the mask.
// No-op where the sysfs data is missing.
void ApplyBigCoreAffinity();

// Called from the guest-swap hook. Blocks until the next frame is due.
void WaitForFrameSlot();

// Called on shutdown so a waiting swap returns.
void Shutdown();

}  // namespace minininjas::pacing
