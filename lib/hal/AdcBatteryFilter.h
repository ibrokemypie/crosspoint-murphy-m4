#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// Battery percent for boards that read the cell through an ADC divider (X4,
// Murphy M4). The SDK's percentageFromMillivolts snaps to 10% steps; smoothing
// those steps made the display count 100, 99 ... 90 within a few page turns
// whenever the voltage hovered at a step boundary, then stall for hours. Here
// the millivolts are smoothed instead and the percent is interpolated
// continuously inside the same table. Free of Arduino so native tests run it.
namespace adcbattery {

// The SDK's LIION_NOTCH_MV (freeink-sdk BatteryMonitor.cpp): battery mV at 0%,
// 10%, ... 100%. Copied because the SDK keeps it private.
constexpr uint16_t NOTCH_MV[11] = {3450, 3680, 3740, 3770, 3790, 3820, 3870, 3920, 3980, 4060, 4200};

// Linear interpolation between the table's points; 0 below 0%, 100 at or above
// the 100% point. 0 mV (a failed read) is 0%.
inline uint16_t percentFromMillivolts(const float mv) {
  if (!(mv > NOTCH_MV[0])) return 0;
  if (mv >= NOTCH_MV[10]) return 100;
  int i = 1;
  while (mv >= NOTCH_MV[i]) ++i;  // stops by i == 10, since mv < NOTCH_MV[10]
  const float lo = NOTCH_MV[i - 1];
  const float hi = NOTCH_MV[i];
  const float pct = 10.0f * static_cast<float>(i - 1) + 10.0f * (mv - lo) / (hi - lo);
  return static_cast<uint16_t>(std::lround(pct));
}

inline uint16_t median3(uint16_t a, uint16_t b, const uint16_t c) {
  if (a > b) std::swap(a, b);
  return c < a ? a : (c > b ? b : c);
}

class Filter {
 public:
  // How fast the smoothed voltage follows the samples: a time constant, so a
  // device turning pages every few seconds and one polled once a minute settle
  // alike. Long enough to ride out the sag of an e-ink refresh.
  static constexpr float TIME_CONSTANT_MS = 60000.0f;

  explicit Filter(const unsigned long pollMs) : pollMs_(pollMs) {}

  // True when a new sample is due (always before the first one).
  bool due(const unsigned long nowMs) const { return !primed_ || nowMs - lastPollMs_ >= pollMs_; }

  // Feeds a median-of-three sample taken at nowMs. The first one is taken as is.
  void addSample(const unsigned long nowMs, const uint16_t sampleMv) {
    if (!primed_) {
      mv_ = sampleMv;
      primed_ = true;
    } else {
      const float dt = static_cast<float>(nowMs - lastPollMs_);
      const float alpha = 1.0f - std::exp(-dt / TIME_CONSTANT_MS);
      mv_ += alpha * (static_cast<float>(sampleMv) - mv_);
    }
    lastPollMs_ = nowMs;
  }

  bool primed() const { return primed_; }
  float millivolts() const { return mv_; }
  uint16_t percent() const { return primed_ ? percentFromMillivolts(mv_) : 0; }

 private:
  unsigned long pollMs_;
  unsigned long lastPollMs_ = 0;
  float mv_ = 0.0f;
  bool primed_ = false;
};

}  // namespace adcbattery
