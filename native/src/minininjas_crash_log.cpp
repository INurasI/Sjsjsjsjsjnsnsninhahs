#include "minininjas_crash_log.h"

#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace minininjas::android {
namespace {

constexpr int kSignals[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP};
constexpr int kSignalCount = static_cast<int>(sizeof(kSignals) / sizeof(kSignals[0]));

// The SDK raises SIGSEGV for guest memory faults that it handles itself, and those can
// happen often. Only the first few records are written; the rest just pass through.
constexpr int kMaxRecords = 8;

char g_path[512] = {};
struct sigaction g_previous[kSignalCount] = {};
volatile int g_records = 0;

void Put(int fd, const char* s) {
  if (fd >= 0 && s) {
    (void)!write(fd, s, std::strlen(s));
  }
}

void PutHex(int fd, uintptr_t value) {
  char buf[2 + sizeof(uintptr_t) * 2 + 1];
  char* end = buf + sizeof(buf);
  *--end = '\0';
  do {
    *--end = "0123456789abcdef"[value & 0xF];
    value >>= 4;
  } while (value != 0);
  *--end = 'x';
  *--end = '0';
  Put(fd, end);
}

void PutDec(int fd, int value) {
  char buf[16];
  char* end = buf + sizeof(buf);
  *--end = '\0';
  unsigned int v = value < 0 ? 0u - static_cast<unsigned int>(value) : static_cast<unsigned int>(value);
  do {
    *--end = static_cast<char>('0' + v % 10);
    v /= 10;
  } while (v != 0);
  if (value < 0) {
    *--end = '-';
  }
  Put(fd, end);
}

void PutAddress(int fd, const char* label, uintptr_t pc) {
  Put(fd, label);
  PutHex(fd, pc);
  Dl_info info{};
  if (dladdr(reinterpret_cast<void*>(pc), &info) != 0 && info.dli_fname != nullptr) {
    Put(fd, "  ");
    Put(fd, info.dli_fname);
    if (info.dli_fbase != nullptr) {
      Put(fd, " +");
      PutHex(fd, pc - reinterpret_cast<uintptr_t>(info.dli_fbase));
    }
    if (info.dli_sname != nullptr) {
      Put(fd, " ");
      Put(fd, info.dli_sname);
    }
  }
  Put(fd, "\n");
}

int IndexOf(int sig) {
  for (int i = 0; i < kSignalCount; ++i) {
    if (kSignals[i] == sig) {
      return i;
    }
  }
  return -1;
}

void Handler(int sig, siginfo_t* info, void* context) {
  if (g_records < kMaxRecords) {
    g_records = g_records + 1;
    int fd = open(g_path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (fd >= 0) {
      Put(fd, "signal ");
      PutDec(fd, sig);
      Put(fd, " code ");
      PutDec(fd, info != nullptr ? info->si_code : 0);
      Put(fd, " fault address ");
      PutHex(fd, info != nullptr ? reinterpret_cast<uintptr_t>(info->si_addr) : 0);
      Put(fd, "\n");
      if (context != nullptr) {
        const auto* uc = static_cast<const ucontext_t*>(context);
#if defined(__aarch64__)
        PutAddress(fd, "pc ", static_cast<uintptr_t>(uc->uc_mcontext.pc));
        PutAddress(fd, "lr ", static_cast<uintptr_t>(uc->uc_mcontext.regs[30]));
#elif defined(__x86_64__)
        PutAddress(fd, "pc ", static_cast<uintptr_t>(uc->uc_mcontext.gregs[REG_RIP]));
#endif
      }
      Put(fd, "\n");
      close(fd);
    }
  }

  // Hand the signal on. A previous handler that returns has recovered the fault (ART
  // null checks, SDK guest faults), so return and let execution resume. Without one,
  // restore the default action: returning re-executes the fault and the process dies.
  const int i = IndexOf(sig);
  if (i >= 0) {
    const struct sigaction& prev = g_previous[i];
    if ((prev.sa_flags & SA_SIGINFO) != 0) {
      if (prev.sa_sigaction != nullptr) {
        prev.sa_sigaction(sig, info, context);
        return;
      }
    } else if (prev.sa_handler != SIG_DFL && prev.sa_handler != SIG_IGN &&
               prev.sa_handler != nullptr) {
      prev.sa_handler(sig);
      return;
    }
  }
  struct sigaction dfl {};
  dfl.sa_handler = SIG_DFL;
  sigaction(sig, &dfl, nullptr);
}

}  // namespace

void InstallNativeCrashLog(const std::string& dir) {
  if (dir.empty() || dir.size() + 32 >= sizeof(g_path)) {
    return;
  }
  std::snprintf(g_path, sizeof(g_path), "%s/native_crash.txt", dir.c_str());
  for (int i = 0; i < kSignalCount; ++i) {
    struct sigaction sa {};
    sa.sa_sigaction = Handler;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    sigaction(kSignals[i], &sa, &g_previous[i]);
  }
}

}  // namespace minininjas::android
