#include "minininjas_performance_hint.h"

#include <dlfcn.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <mutex>
#include <string>
#include <vector>

#include <rex/logging.h>

namespace minininjas::hint {
namespace {

// The ADPF entry points. They are resolved with dlsym because they only
// exist from API 33 on, and the port's minimum is API 26.
struct Api {
  void* (*get_manager)() = nullptr;
  void* (*create_session)(void*, const int32_t*, size_t, int64_t) = nullptr;
  int64_t (*get_preferred_update_rate)(void*) = nullptr;
  int (*update_target)(void*, int64_t) = nullptr;
  int (*report)(void*, int64_t) = nullptr;
  int (*set_threads)(void*, const int32_t*, size_t) = nullptr;
};

enum class State {
  kIdle,        // Nothing has been asked for yet.
  kOff,         // The player turned the hint off.
  kUnavailable, // The device or the OS version has no ADPF.
  kFailed,      // ADPF is there but refused to work.
  kActive,
};

// How many reports in a row may fail before the hint is given up on. A dead
// session (the service went away) stays dead, and retrying it every frame
// would cost more than the hint ever gives back.
constexpr int kMaxConsecutiveFailures = 100;

// The frame budget used when the system does not tell us its own rate.
constexpr int64_t kFallbackFrameNanos = 1'000'000'000LL / 60;

std::mutex g_mutex;
State g_state = State::kIdle;
bool g_enabled = true;
int g_fps_limit = 0;
int64_t g_target_nanos = 0;
std::vector<int32_t> g_threads;

Api g_api;
bool g_api_resolved = false;
void* g_session = nullptr;
int64_t g_reported_target = 0;
int g_failures = 0;
bool g_failed_logged = false;
bool g_thread_warning_logged = false;

pid_t CurrentTid() { return static_cast<pid_t>(syscall(SYS_gettid)); }

// A thread that has already left would make the whole call fail: the list
// the system gets replaces the one it had.
bool ThreadAlive(int32_t tid) {
  if (tid <= 0) {
    return false;
  }
  const std::string path = "/proc/self/task/" + std::to_string(tid);
  return access(path.c_str(), F_OK) == 0;
}

template <typename T>
void Resolve(void* library, T& function, const char* name) {
  function = reinterpret_cast<T>(dlsym(library, name));
}

// Resolves the API once. Returns false when the device has no ADPF at all.
bool ResolveApi() {
  if (g_api_resolved) {
    return g_api.get_manager != nullptr;
  }
  g_api_resolved = true;

  void* library = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
  if (library == nullptr) {
    REXLOG_INFO("[hint] libandroid.so is not available; no performance hint");
    return false;
  }
  Resolve(library, g_api.get_manager, "APerformanceHint_getManager");
  Resolve(library, g_api.create_session, "APerformanceHint_createSession");
  Resolve(library, g_api.get_preferred_update_rate,
          "APerformanceHint_getPreferredUpdateRateNanos");
  Resolve(library, g_api.update_target, "APerformanceHint_updateTargetWorkDuration");
  Resolve(library, g_api.report, "APerformanceHint_reportActualWorkDuration");
  Resolve(library, g_api.set_threads, "APerformanceHint_setThreads");

  if (!g_api.get_manager || !g_api.create_session || !g_api.update_target || !g_api.report) {
    REXLOG_INFO("[hint] the Android performance hint needs API 33; running without it");
    return false;
  }
  return true;
}

// The frame budget the system is told about.
//
// With a frame limit the player's own number is the truth. Without one the
// game is allowed to run as fast as it can, so the budget is one display
// refresh: the system itself says how often it wants to be called, and a
// 120 Hz phone then gets a 8.3 ms budget instead of a 16.7 ms one.
int64_t TargetNanosLocked() {
  if (!g_enabled) {
    return 0;
  }
  if (g_fps_limit > 0) {
    return 1'000'000'000LL / g_fps_limit;
  }
  if (g_api.get_preferred_update_rate && g_api.get_manager) {
    void* manager = g_api.get_manager();
    if (manager != nullptr) {
      const int64_t preferred = g_api.get_preferred_update_rate(manager);
      if (preferred > 0) {
        return preferred;
      }
    }
  }
  return kFallbackFrameNanos;
}

// Creates the session. The threads are the ones registered so far: the
// guest's main thread and the thread that presents the frame.
void EnsureSessionLocked() {
  if (g_session != nullptr || g_state == State::kFailed || !g_enabled) {
    return;
  }
  if (!ResolveApi()) {
    g_state = State::kUnavailable;
    return;
  }
  if (g_threads.empty()) {
    return;
  }
  if (g_target_nanos <= 0) {
    // Nobody has configured the budget yet (the frame arrived before the
    // settings did). A session without a budget would be a lie, so the
    // ordinary frame is used.
    g_target_nanos = TargetNanosLocked();
  }
  void* manager = g_api.get_manager();
  if (manager == nullptr) {
    g_state = State::kUnavailable;
    return;
  }
  g_session = g_api.create_session(manager, g_threads.data(), g_threads.size(), g_target_nanos);
  if (g_session == nullptr) {
    // A session with several threads can be refused when one of them is not
    // allowed to be hinted. Try with the first thread alone before giving up.
    g_session = g_api.create_session(manager, g_threads.data(), 1, g_target_nanos);
    if (g_session == nullptr) {
      REXLOG_WARN("[hint] the performance hint was refused by the system; running without it");
      g_state = State::kFailed;
      return;
    }
    g_threads.resize(1);
  }
  g_state = State::kActive;
  REXLOG_INFO("[hint] performance hint active for {} thread(s), target {:.1} ms", g_threads.size(),
              static_cast<double>(g_target_nanos) / 1e6);
}

// Sends the current thread list to the session, dropping the threads that
// have already left.
bool PushThreadsLocked() {
  if (g_session == nullptr || !g_api.set_threads) {
    return false;
  }
  std::vector<int32_t> alive;
  alive.reserve(g_threads.size());
  for (const int32_t tid : g_threads) {
    if (ThreadAlive(tid)) {
      alive.push_back(tid);
    }
  }
  if (alive.empty()) {
    return false;
  }
  if (g_api.set_threads(g_session, alive.data(), alive.size()) != 0) {
    return false;
  }
  g_threads = std::move(alive);
  return true;
}

}  // namespace

void Configure(bool enabled, int fps_limit) {
  std::lock_guard lock(g_mutex);
  g_enabled = enabled;
  g_fps_limit = fps_limit > 0 ? fps_limit : 0;

  if (!g_enabled) {
    // The session stays, but nothing is reported and nothing is logged: the
    // player asked for the system to be left alone.
    if (g_state != State::kOff) {
      REXLOG_INFO("[hint] performance hint off");
    }
    g_state = State::kOff;
    g_target_nanos = 0;
    return;
  }

  // Turning it back on after it was off: the session may still be there.
  if (g_state == State::kOff) {
    g_state = State::kIdle;
    g_failures = 0;
  }
  if (g_state == State::kUnavailable || g_state == State::kFailed) {
    return;
  }
  if (!ResolveApi()) {
    g_state = State::kUnavailable;
    return;
  }

  g_target_nanos = TargetNanosLocked();
  EnsureSessionLocked();
  if (g_session == nullptr) {
    return;
  }
  // The session may have survived the time the hint was off: it is active
  // again, and the budget has to be sent again.
  g_state = State::kActive;
  if (g_api.update_target && g_target_nanos != g_reported_target) {
    if (g_api.update_target(g_session, g_target_nanos) == 0) {
      g_reported_target = g_target_nanos;
    }
  }
}

void AddThread(int tid) {
  if (tid <= 0) {
    return;
  }
  std::lock_guard lock(g_mutex);
  if (!g_enabled || g_state == State::kUnavailable || g_state == State::kFailed) {
    return;
  }
  if (std::find(g_threads.begin(), g_threads.end(), tid) != g_threads.end()) {
    return;
  }
  g_threads.push_back(tid);
  if (g_session == nullptr) {
    EnsureSessionLocked();
    return;
  }
  // The session already exists: Android 14 and later can add threads to it.
  if (!PushThreadsLocked()) {
    if (!g_thread_warning_logged) {
      REXLOG_WARN("[hint] the performance hint would not take another thread");
      g_thread_warning_logged = true;
    }
    g_threads.pop_back();
  }
}

void ReportFrame(int64_t work_nanos) {
  std::lock_guard lock(g_mutex);
  if (g_state == State::kOff || g_state == State::kUnavailable || g_state == State::kFailed) {
    return;
  }
  if (g_session == nullptr) {
    // The presenting thread is the one that reports, so it joins the session
    // here if it was not registered before.
    const auto tid = static_cast<int32_t>(CurrentTid());
    if (std::find(g_threads.begin(), g_threads.end(), tid) == g_threads.end()) {
      g_threads.push_back(tid);
    }
    EnsureSessionLocked();
    if (g_session == nullptr) {
      return;
    }
  }
  if (!g_api.report) {
    return;
  }
  // A frame that took no measurable time would tell the system the workload
  // is free, which is the opposite of the truth.
  const int result = g_api.report(g_session, work_nanos > 0 ? work_nanos : 1);
  if (result == 0) {
    g_failures = 0;
    return;
  }
  if (++g_failures >= kMaxConsecutiveFailures) {
    if (!g_failed_logged) {
      REXLOG_WARN("[hint] the performance hint stopped working; running without it");
      g_failed_logged = true;
    }
    g_state = State::kFailed;
  }
}

std::string Status() {
  std::lock_guard lock(g_mutex);
  switch (g_state) {
    case State::kOff:
      return "off";
    case State::kUnavailable:
      return "unavailable";
    case State::kFailed:
      return "failed";
    case State::kActive:
      return "on";
    case State::kIdle:
    default:
      return "on (not started)";
  }
}

bool Active() {
  std::lock_guard lock(g_mutex);
  return g_state == State::kActive;
}

}  // namespace minininjas::hint
