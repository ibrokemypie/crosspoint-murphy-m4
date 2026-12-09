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

TEST(AutoSyncPolicy, EarlyJoinFailureRetriesUntilTimeout) {
  using koautosync::JoinFailure;
  // The M4 log: "Saved network failed" 2.5 s into a 15 s join.
  EXPECT_EQ(koautosync::onJoinFailureStatus(2500, 2500, 15000, 2000), JoinFailure::Retry);
  EXPECT_EQ(koautosync::onJoinFailureStatus(3000, 500, 15000, 2000), JoinFailure::Wait);
  EXPECT_EQ(koautosync::onJoinFailureStatus(14999, 2000, 15000, 2000), JoinFailure::Retry);
}

TEST(AutoSyncPolicy, JoinFailureGivesUpAtTimeout) {
  using koautosync::JoinFailure;
  EXPECT_EQ(koautosync::onJoinFailureStatus(15000, 0, 15000, 2000), JoinFailure::GiveUp);
  EXPECT_EQ(koautosync::onJoinFailureStatus(20000, 5000, 15000, 2000), JoinFailure::GiveUp);
}

TEST(AutoSyncPolicy, OnlyAPullThatMovedRestarts) {
  EXPECT_TRUE(koautosync::restartAfterSync(false, false));  // manual sync: unchanged
  EXPECT_TRUE(koautosync::restartAfterSync(false, true));
  EXPECT_TRUE(koautosync::restartAfterSync(true, true));
  EXPECT_FALSE(koautosync::restartAfterSync(true, false));  // failed or no-op auto pull
}

TEST(AutoSyncPolicy, AlternateRecordOnlyForSmartSync) {
  EXPECT_FALSE(koautosync::fetchAlternateRecord(false, false, false));
  EXPECT_FALSE(koautosync::fetchAlternateRecord(false, true, true));
  EXPECT_TRUE(koautosync::fetchAlternateRecord(true, false, false));  // manual smart sync: always both
}

TEST(AutoSyncPolicy, AutoPullFetchesAlternateOnlyWhenPrimaryMissing) {
  EXPECT_FALSE(koautosync::fetchAlternateRecord(true, true, false));  // m4-serial-v4.log's wasted 2.4 s GET
  EXPECT_TRUE(koautosync::fetchAlternateRecord(true, true, true));
}
