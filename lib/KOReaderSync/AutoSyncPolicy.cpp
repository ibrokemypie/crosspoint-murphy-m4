#include "AutoSyncPolicy.h"

namespace koautosync {

bool enabled(const bool settingOn, const bool hasCredentials) { return settingOn && hasCredentials; }

bool shouldPull(const ProgressComparison comparison) { return comparison == ProgressComparison::RemoteAhead; }

bool shouldPush(const bool remoteFound, const ProgressComparison comparison) {
  if (!remoteFound) return true;
  return comparison == ProgressComparison::LocalAhead;
}

}  // namespace koautosync
