#include <gtest/gtest.h>

#include "util/InputStallGuard.h"
#include "util/PowerButtonInput.h"

TEST(InputStallGuard, FirstPassIsNeverAStall) {
  InputStallGuard guard;
  EXPECT_FALSE(guard.update(50000));
}

TEST(InputStallGuard, NormalPassesAreNotStalls) {
  InputStallGuard guard;
  guard.update(0);
  EXPECT_FALSE(guard.update(50));
  EXPECT_FALSE(guard.update(1050));  // exactly STALL_MS apart
}

TEST(InputStallGuard, AGapPastTheLimitIsAStallOnce) {
  InputStallGuard guard;
  guard.update(16595);
  EXPECT_TRUE(guard.update(24695));  // the 7979 ms auto-pull loop in m4-serial-v4.log
  EXPECT_FALSE(guard.update(24705));
}

TEST(InputStallGuard, SurvivesMillisWrap) {
  InputStallGuard guard;
  const unsigned long nearWrap = static_cast<unsigned long>(-1) - 100;
  guard.update(nearWrap);
  EXPECT_FALSE(guard.update(nearWrap + 500));
  EXPECT_TRUE(guard.update(nearWrap + 500 + 2000));
}

// The discard path relies on PowerButtonInput: consume() before the update that
// sees a stall-length hold keeps that hold from requesting sleep or a click.
TEST(InputStallGuard, ConsumedPowerHoldNeverSleepsAndItsReleaseIsConsumed) {
  PowerButtonInput power;
  power.begin(false, false);
  power.update(true, false, 50, 1000);  // pressed just before the stall
  power.consume();                      // stall detected: drop the press
  power.update(true, false, 8152, 1000);
  EXPECT_FALSE(power.shouldSleep());
  power.update(false, true, 8160, 1000);  // the release lands after debounce
  EXPECT_FALSE(power.shouldSleep());
  EXPECT_FALSE(power.wasShortReleased());
  EXPECT_TRUE(power.wasReleaseConsumed());
  // The next press is normal again.
  power.update(true, false, 1200, 1000);
  EXPECT_TRUE(power.shouldSleep());
}

TEST(InputStallGuard, WithoutTheDiscardTheStallReadsAsAHoldToSleep) {
  PowerButtonInput power;
  power.begin(false, false);
  power.update(true, false, 50, 1000);
  power.update(true, false, 8152, 1000);
  EXPECT_TRUE(power.shouldSleep());  // the bug the discard prevents
}
