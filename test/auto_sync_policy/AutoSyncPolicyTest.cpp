#include <gtest/gtest.h>

#include "AutoSyncPolicy.h"

TEST(AutoSyncPolicy, EnabledNeedsSettingAndCredentials) {
  EXPECT_TRUE(koautosync::enabled(true, true));
  EXPECT_FALSE(koautosync::enabled(true, false));
  EXPECT_FALSE(koautosync::enabled(false, true));
  EXPECT_FALSE(koautosync::enabled(false, false));
}

TEST(AutoSyncPolicy, PullsOnlyWhenRemoteAhead) {
  EXPECT_TRUE(koautosync::shouldPull(ProgressComparison::RemoteAhead));
  EXPECT_FALSE(koautosync::shouldPull(ProgressComparison::LocalAhead));
  EXPECT_FALSE(koautosync::shouldPull(ProgressComparison::Synchronized));
  EXPECT_FALSE(koautosync::shouldPull(ProgressComparison::Unknown));
}

TEST(AutoSyncPolicy, PushesWhenServerHasNoRecord) {
  // With no remote record the comparison is never computed; any value must push.
  EXPECT_TRUE(koautosync::shouldPush(false, ProgressComparison::Unknown));
  EXPECT_TRUE(koautosync::shouldPush(false, ProgressComparison::RemoteAhead));
}

TEST(AutoSyncPolicy, PushesOnlyWhenLocalAhead) {
  EXPECT_TRUE(koautosync::shouldPush(true, ProgressComparison::LocalAhead));
  EXPECT_FALSE(koautosync::shouldPush(true, ProgressComparison::RemoteAhead));
  EXPECT_FALSE(koautosync::shouldPush(true, ProgressComparison::Synchronized));
  EXPECT_FALSE(koautosync::shouldPush(true, ProgressComparison::Unknown));
}
