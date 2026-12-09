#include "AutoSyncPolicy.h"

namespace koautosync {

bool enabled(const bool settingOn, const bool hasCredentials) { return settingOn && hasCredentials; }

bool shouldPull(const ProgressComparison comparison) { return comparison == ProgressComparison::RemoteAhead; }

bool shouldPush(const bool remoteFound, const ProgressComparison comparison) {
  if (!remoteFound) return true;
  return comparison == ProgressComparison::LocalAhead;
}

}  // namespace koautosync

namespace koautosync {

JoinFailure onJoinFailureStatus(const unsigned long elapsedMs, const unsigned long sinceLastBeginMs,
                                const unsigned long timeoutMs, const unsigned long retryGapMs) {
  if (elapsedMs >= timeoutMs) return JoinFailure::GiveUp;
  if (sinceLastBeginMs >= retryGapMs) return JoinFailure::Retry;
  return JoinFailure::Wait;
}

}  // namespace koautosync

namespace koautosync {

bool restartAfterSync(const bool autoPull, const bool positionApplied) { return !autoPull || positionApplied; }

bool fetchAlternateRecord(const bool smartSync, const bool autoPull, const bool primaryNotFound) {
  return smartSync && (!autoPull || primaryNotFound);
}

}  // namespace koautosync
