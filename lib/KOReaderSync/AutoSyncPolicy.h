#pragma once

#include <cstdint>

#include "ProgressComparison.h"

// Decisions for automatic progress sync: pull when a book opens, push when it
// closes or the device sleeps. Kept free of Arduino so native tests can run them.
namespace koautosync {

// Whether auto sync may run: it needs the setting on and sync credentials.
bool enabled(bool settingOn, bool hasCredentials);

// On open: jump only when the server's position is ahead of this device's.
bool shouldPull(ProgressComparison comparison);

// On close or sleep: push when the server has no record for the book, or this
// device is ahead. A server ahead is left alone, so a book opened here while
// the pull failed cannot drag another device's further position back.
bool shouldPush(bool remoteFound, ProgressComparison comparison);

}  // namespace koautosync

namespace koautosync {

enum class JoinFailure : uint8_t { Wait, Retry, GiveUp };

// What an unattended join does when the station reports a failed status
// (connect failed, network not found). Right after the radio's first start
// that status can come within ~2.5 s although the network is there, so the
// join retries WiFi.begin every retryGapMs and gives up only at timeoutMs.
JoinFailure onJoinFailureStatus(unsigned long elapsedMs, unsigned long sinceLastBeginMs, unsigned long timeoutMs,
                                unsigned long retryGapMs);

}  // namespace koautosync

namespace koautosync {

// Whether leaving KOReaderSyncActivity reboots into the reader to defragment
// the heap. Manual sync always does; an auto pull only when it moved the
// position, so a failed or no-op pull returns to the book without a restart.
bool restartAfterSync(bool autoPull, bool positionApplied);

// Whether a sync also fetches the record under the other document id (smart
// sync). An auto pull does so only when the configured id has no record.
bool fetchAlternateRecord(bool smartSync, bool autoPull, bool primaryNotFound);

}  // namespace koautosync
