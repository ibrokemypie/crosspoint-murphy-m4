#include <gtest/gtest.h>

#include "AdcBatteryFilter.h"

using adcbattery::Filter;
using adcbattery::percentFromMillivolts;

TEST(AdcBatteryPercent, EdgesAndFailedRead) {
  EXPECT_EQ(percentFromMillivolts(0.0f), 0);  // failed read, never "full"
  EXPECT_EQ(percentFromMillivolts(3000.0f), 0);
  EXPECT_EQ(percentFromMillivolts(3450.0f), 0);
  EXPECT_EQ(percentFromMillivolts(4200.0f), 100);
  EXPECT_EQ(percentFromMillivolts(4350.0f), 100);
}

TEST(AdcBatteryPercent, TablePointsAreExact) {
  for (int i = 0; i <= 10; ++i) {
    EXPECT_EQ(percentFromMillivolts(adcbattery::NOTCH_MV[i]), i * 10) << "point " << i;
  }
}

TEST(AdcBatteryPercent, InterpolatesInsideTheTopBand) {
  // 90% at 4060 mV, 100% at 4200 mV: the top band is continuous, not a step at 4130.
  EXPECT_EQ(percentFromMillivolts(4130.0f), 95);
  EXPECT_EQ(percentFromMillivolts(4172.0f), 98);
  EXPECT_EQ(percentFromMillivolts(4074.0f), 91);
  EXPECT_EQ(percentFromMillivolts(3565.0f), 5);  // halfway between 3450 and 3680
}

TEST(AdcBatteryPercent, MonotonicAcrossTheRange) {
  uint16_t last = 0;
  for (int mv = 3400; mv <= 4250; ++mv) {
    const uint16_t p = percentFromMillivolts(static_cast<float>(mv));
    EXPECT_GE(p, last) << mv;
    last = p;
  }
}

TEST(AdcBatteryMedian, PicksTheMiddleOfAnyOrder) {
  EXPECT_EQ(adcbattery::median3(1, 2, 3), 2);
  EXPECT_EQ(adcbattery::median3(3, 2, 1), 2);
  EXPECT_EQ(adcbattery::median3(2, 3, 1), 2);
  EXPECT_EQ(adcbattery::median3(1, 3, 2), 2);
  EXPECT_EQ(adcbattery::median3(4100, 0, 4120), 4100);  // one dropped read is rejected
}

TEST(AdcBatteryFilter, FirstReadingGoesStraightIn) {
  Filter f(1500);
  EXPECT_FALSE(f.primed());
  EXPECT_EQ(f.percent(), 0);
  EXPECT_TRUE(f.due(0));
  f.addSample(123456, 4130);
  EXPECT_TRUE(f.primed());
  EXPECT_FLOAT_EQ(f.millivolts(), 4130.0f);
  EXPECT_EQ(f.percent(), 95);
}

TEST(AdcBatteryFilter, RateLimitedToThePollInterval) {
  Filter f(1500);
  f.addSample(10000, 4100);
  EXPECT_FALSE(f.due(10000));
  EXPECT_FALSE(f.due(11499));
  EXPECT_TRUE(f.due(11500));
}

TEST(AdcBatteryFilter, RateLimitSurvivesMillisWrap) {
  Filter f(1500);
  const unsigned long nearWrap = static_cast<unsigned long>(-1) - 500;
  f.addSample(nearWrap, 4100);
  EXPECT_FALSE(f.due(nearWrap + 1000));  // wraps past zero, 1000 ms later
  EXPECT_TRUE(f.due(nearWrap + 1500));
}

TEST(AdcBatteryFilter, ABriefSagMovesItLittle) {
  Filter f(1500);
  f.addSample(0, 4180);
  f.addSample(1500, 3900);  // an e-ink refresh sag, 1.5 s later
  EXPECT_GT(f.millivolts(), 4170.0f);
  EXPECT_GE(f.percent(), 98);  // 99 before the sag
}

TEST(AdcBatteryFilter, FollowsASustainedDropOverMinutes) {
  Filter f(1500);
  f.addSample(0, 4180);
  unsigned long t = 0;
  for (int i = 0; i < 200; ++i) {  // 5 minutes at 1.5 s polls
    t += 1500;
    f.addSample(t, 4060);
  }
  EXPECT_NEAR(f.millivolts(), 4060.0f, 1.0f);
  EXPECT_EQ(f.percent(), 90);
}

TEST(AdcBatteryFilter, ALongGapTrustsTheNewSampleMostly) {
  Filter f(1500);
  f.addSample(0, 4180);
  f.addSample(600000, 3980);  // ten minutes without a poll
  EXPECT_NEAR(f.millivolts(), 3980.0f, 1.0f);
}
