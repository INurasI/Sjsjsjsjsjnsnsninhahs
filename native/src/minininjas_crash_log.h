// Native crash record for the player's log folder (files/logs/native_crash.txt).
#pragma once

#include <string>

namespace minininjas::android {

// Installs signal handlers that append the faulting PC/LR and the library each address
// belongs to, then pass the signal on to the previous handler. Install before the SDK's
// exception handler so that the SDK can fall back to this one for non-guest faults.
void InstallNativeCrashLog(const std::string& dir);

}  // namespace minininjas::android
