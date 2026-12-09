#pragma once

#include "AutoSyncPending.h"

// The device half of the pending-progress list (lib/KOReaderSync/AutoSyncPending.h):
// where it lives on the SD card, and the sleep-time drain that pushes it.
namespace autosyncdrain {

constexpr char PENDING_FILE[] = "/.crosspoint/autosync-pending.txt";

// One deadline over the whole sleep-time drain: the join, every fetch and every
// upload. What it does not reach stays on the list for the next sleep.
constexpr unsigned long DRAIN_BUDGET_MS = 30000;

// Adds or replaces the book in the pending list on the SD card. No network.
// Takes no RenderLock, so callers already holding it may call it.
void recordPending(const koautosync::PendingBook& book);

// Whether auto sync may run now: setting on, credentials, battery, a saved
// network. Loads WIFI_STORE. Takes no RenderLock.
bool autoSyncAllowed();

// On the way into sleep: if the list is not empty and auto sync is allowed,
// joins the saved network once and pushes each book whose server position is
// not ahead, within DRAIN_BUDGET_MS. Takes the RenderLock only around SD access,
// so it must be called with the lock released. Leaves the radio as it found it.
void drainOnSleep();

}  // namespace autosyncdrain
