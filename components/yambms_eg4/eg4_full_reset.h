// Decides when YamBMS may step from a normal full charge up to the 56 V "full reset".
// Plain C++ with no ESPHome code in it, so bench-test/full_reset_test.cpp can check it on a PC.
// Used by packages/custom/yambms_maintenance_charge.yaml.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace yambms_eg4 {

// Remember when a pack last raised its full flag. True if the stored time changed.
// At most once an hour per pack: the flag can flip many times a minute, and every change is a flash write.
inline bool stamp_full(uint32_t &last_full, uint32_t now_s) {
  if (last_full != 0 && now_s >= last_full && now_s - last_full < 3600) return false;
  last_full = now_s;
  return true;
}

// Days since the pack that has waited longest was full. NAN if any pack was never seen full.
inline float days_since_reset(const uint32_t *last_full, size_t n, uint32_t now_s) {
  float oldest = 0;
  for (size_t i = 0; i < n; i++) {
    if (last_full[i] == 0) return NAN;
    const float days = now_s > last_full[i] ? (now_s - last_full[i]) / 86400.0f : 0.0f;
    if (days > oldest) oldest = days;
  }
  return oldest;
}

// Never seen counts as due.
inline bool reset_due(float days, float interval_days) {
  if (std::isnan(interval_days)) return false;
  return std::isnan(days) || days >= interval_days;
}

// True only if every pack reports a spread, and none is above the limit.
inline bool packs_even(const float *delta_v, size_t n, float max_delta_v) {
  for (size_t i = 0; i < n; i++)
    if (std::isnan(delta_v[i]) || delta_v[i] > max_delta_v + 0.0005f) return false;
  return true;
}

// True once a condition has held without a break for hold_ms.
class HoldTimer {
 public:
  bool update(bool condition, uint32_t now_ms, uint32_t hold_ms) {
    if (!condition) {
      this->running_ = false;
      return false;
    }
    if (!this->running_) {
      this->running_ = true;
      this->since_ = now_ms;
    }
    return now_ms - this->since_ >= hold_ms;
  }
  void reset() { this->running_ = false; }

 private:
  bool running_{false};
  uint32_t since_{0};
};

}  // namespace yambms_eg4
