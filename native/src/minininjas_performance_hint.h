// The Android Dynamic Performance Framework (ADPF).
//
// A phone's governor does not know what the app is doing. It sees a process
// that alternates between a long burst of CPU work (the recompiled game) and
// a long wait (the GPU, the display, the frame limiter), and it averages the
// two. The result, seen on several phones, is that the big cores stay at a
// third of their clock for a workload that is actually CPU bound half the
// time.
//
// ADPF (Android 13, API 33) is the way to tell the system the truth: name the
// threads that carry the frame, give the system the frame budget, and report
// how long each frame really took. The system then keeps those threads (and,
// on Android 15, the GPU) at a clock that fits the work.
//
// Everything here is optional. The functions live in libandroid.so from API
// 33 on, so they are resolved with dlsym and their absence is not an error:
// the port simply runs without the hint. Nothing is called through a pointer
// that was not found, and no failure is allowed to reach the frame path.
//
// The idea and the API shape come from SansNope/MarathonRecomp-Android, which
// solves the same problem for a different recompilation.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace minininjas::hint {

// Turns the hint on or off and tells it what frame rate the player asked
// for.
//
//   enabled == false  the hint stops reporting and stays quiet. The session
//                     is kept (the NDK has no way to destroy one) but no
//                     frame is reported and nothing is logged again, so the
//                     toggle is clean in both directions.
//   fps_limit == 0    the game is not limited, so the budget is one display
//                     refresh: the rate the system asks for itself.
//   fps_limit  > 0    the budget is one frame of that rate.
//
// Called when the settings are known and again whenever the player changes
// the hint or the frame limit while the game runs.
void Configure(bool enabled, int fps_limit);

// Registers a thread that carries the frame's work. The guest's main thread
// is registered by the app when the module is launched; the thread that
// presents the frame registers itself when it reports the first frame.
void AddThread(int tid);

// Reports the work one frame took, in nanoseconds. The work excludes the
// time the port spent waiting for the frame limiter: the point of the hint
// is how long the machine actually had to work.
void ReportFrame(int64_t work_nanos);

// "on", "off", "unavailable" (the device has no ADPF) or "failed".
std::string Status();

// The frame budget the system was told about, in nanoseconds. 0 when the
// hint is off or has not started.
int64_t TargetNanos();

// How many threads are in the session. The screen shows it, because it is
// the difference between "the hint works" and "the hint works for the
// thread that carries the frame".
size_t ThreadCount();

// True when the hint is active.
bool Active();

}  // namespace minininjas::hint
