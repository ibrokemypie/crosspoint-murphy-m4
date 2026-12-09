#pragma once

// Button hold times are millis() minus the press edge, and a release is only
// accepted after a debounce sample. When the main loop stalls (a blocking sync,
// a long build) with a key down, the first pass after the stall still sees the
// key held and measures the stall as a hold: a short press became an 8 s
// "hold to sleep" (m4-serial-v4.log, "Power button held 8152ms, sleeping" right
// after a 7979 ms loop). This tells MappedInputManager when the gap since the
// previous input pass is too long to trust a hold measured across it.
class InputStallGuard {
 public:
  static constexpr unsigned long STALL_MS = 1000;

  // Call once per input pass. True when the previous pass was longer ago than STALL_MS.
  bool update(const unsigned long nowMs) {
    const bool stalled = seen && nowMs - lastMs > STALL_MS;
    lastMs = nowMs;
    seen = true;
    return stalled;
  }

 private:
  unsigned long lastMs = 0;
  bool seen = false;
};
