#pragma once

#include <functional>

namespace headlesswifi {

// Joins a saved network with nothing drawn: the last network that worked, or
// else the first saved one. Blocks for at most timeoutMs, retrying
// WiFi.begin on an early failed status (koautosync::onJoinFailureStatus), the
// same rules as WifiSelectionActivity's SavedOnly mode. WIFI_STORE must be
// loaded. Returns true once connected. Used by the automatic progress syncs.
// abort, when set, is polled every 100 ms and ends the join (false) once true.
constexpr unsigned long AUTO_JOIN_TIMEOUT_MS = 15000;
constexpr unsigned long AUTO_JOIN_RETRY_GAP_MS = 2000;
bool joinSavedNetwork(const char* reason, unsigned long timeoutMs = AUTO_JOIN_TIMEOUT_MS,
                      const std::function<bool()>& abort = nullptr);

}  // namespace headlesswifi
