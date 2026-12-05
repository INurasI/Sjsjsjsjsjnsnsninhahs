// The state of the render-mode patch, for the diagnostics the player can see.
//
// The patch itself lives in the header: it is a handful of words in the
// guest's memory and it has to be usable from OnPostLoadXexImage without
// dragging a translation unit in. Only the human-readable status lives here.

#include "minininjas_full_frame.h"

#include <mutex>

namespace minininjas::full_frame {
namespace {
std::mutex g_mutex;
std::string g_status = "not applied yet";
}  // namespace

void SetStatus(const std::string& status) {
  std::lock_guard lock(g_mutex);
  g_status = status;
}

std::string Status() {
  std::lock_guard lock(g_mutex);
  return g_status;
}

}  // namespace minininjas::full_frame
