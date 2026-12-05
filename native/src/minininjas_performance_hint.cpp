#include "minininjas_performance_hint.h"

#include <dlfcn.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <mutex>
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

std::mutex g_mutex;
State g_state = State::kIdle;
int64_t g_target_nanos = 0;
std::vector<int32_t> g_threads;

Api g_api;
bool g_api_resolved = false;
void* g_session = nullptr;
int64_t g_reported_target = 0;

pid_t CurrentTid() { return static_cast<pid_t>(syscall(SYS_gettid)); }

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

// Creates the session. The threads are the ones registered so far: the
// guest's main thread and the thread that presents the frame.
void EnsureSessionLocked() {
  if (g_session != nullptr || g_state == State::kOff || g_state == State::kFailed) {
    return;
  }
  if (!ResolveApi()) {
    g_state = State::kUnavailable;
    return;
  }
  if (g_threads.empty()) {
    return;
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

}  // namespace

void SetTargetFrameNanos(int64_t nanos) {
  std::lock_guard lock(g_mutex);
  g_target_nanos = nanos > 0 ? nanos : 0;
  if (g_target_nanos == 0) {
    g_state = State::kOff;
    return;
  }
  if (g_state == State::kIdle) {
    g_state = State::kIdle;
  }
  EnsureSessionLocked();
  if (g_session != nullptr && g_api.update_target) {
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
  if (std::find(g_threads.begin(), g_threads.end(), tid) != g_threads.end()) {
    return;
  }
  g_threads.push_back(tid);
  if (g_session == nullptr) {
    EnsureSessionLocked();
    return;
  }
  // The session already exists: Android 14 and later can add threads to it.
  if (g_api.set_threads) {
    if (g_api.set_threads(g_session, g_threads.data(), g_threads.size()) != 0) {
      REXLOG_WARN("[hint] the performance hint would not take another thread");
      g_threads.pop_back();
    }
  } else {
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
  g_api.report(g_session, work_nanos > 0 ? work_nanos : 1);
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
