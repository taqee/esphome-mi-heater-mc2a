#pragma once
// Heating decision and protection. No ESPHome dependencies, so it is unit-tested
// on a PC (tests/test_logic.cpp). This is the only code that decides relay state.
#include <cmath>
#include <cstdint>

namespace esphome::mi_heater_mc2a {

struct LogicInput {
  uint32_t now;            // ms
  bool on;                 // user wants the heater on
  float target;            // C
  float temperature;       // C, heater's own sensor, NAN when open, shorted or out of range
  float room;              // C, sensor elsewhere in the room, NAN when there is none or it is lost
  uint32_t temperature_ms; // time of the last sensor update
  uint32_t feedback_ms;    // time of the last valid power board feedback, 0 = none yet
};

// The power board feeds back the mains frequency: 6000 edges a minute at 50 Hz, 7200 at 60 Hz.
// Noise on a loose wire was measured at over 100000, so only this range counts.
inline bool feedback_valid(float edges_per_minute) {
  return edges_per_minute >= 5000.0f && edges_per_minute <= 8200.0f;
}

// The heater warms its own sensor, so a sensor elsewhere in the room is better to regulate on. It may
// read at most this much below the heater's own, which limits the harm if it freezes at an old value.
static constexpr float MAX_ROOM_BELOW = 5.0f;

inline float control_temperature(float own, float room) {
  return std::isnan(own) || std::isnan(room) ? own : std::fmax(room, own - MAX_ROOM_BELOW);
}

class HeaterLogic {
 public:
  static constexpr float HYSTERESIS = 0.5f;
  static constexpr float MAX_ROOM_TEMP = 40.0f;
  static constexpr uint32_t STAGE_HOLD_MS = 30000;    // relay wear: keep a power stage this long
  static constexpr uint32_t MIN_OFF_MS = 30000;       // relay wear: pause between heating cycles
  static constexpr uint32_t SENSOR_STALE_MS = 30000;
  static constexpr uint32_t FEEDBACK_FRESH_MS = 5000;  // needed before a heating cycle starts

  void set_feedback_timeout(uint32_t ms) { this->feedback_timeout_ = ms; }
  bool fault() const { return this->fault_; }
  void reset_fault() { this->fault_ = false; }
  int watts() const { return this->watts_; }

  // Returns the power to apply: 0, 900, 1300 or 2200 W.
  int update(const LogicInput &in) {
    const bool turned_on = in.on && !this->was_on_;
    this->was_on_ = in.on;
    if (turned_on)
      this->on_since_ = in.now;

    // Stock firmware rule: feedback must keep changing the whole time the heater is on.
    if (in.on && in.now - this->on_since_ > this->feedback_timeout_ &&
        in.now - in.feedback_ms > this->feedback_timeout_)
      this->fault_ = true;

    const bool sensor_ok = !std::isnan(in.temperature) && in.now - in.temperature_ms <= SENSOR_STALE_MS;
    if (!in.on || this->fault_ || !sensor_ok || std::isnan(in.target) || in.temperature >= MAX_ROOM_TEMP) {
      this->demand_ = false;
      return this->apply_(0, in.now);
    }

    const float error = in.target - control_temperature(in.temperature, in.room);
    if (error <= -HYSTERESIS) {
      this->demand_ = false;
    } else if (error >= HYSTERESIS || (turned_on && error > 0.0f)) {
      this->demand_ = true;
    }
    if (!this->demand_)
      return this->apply_(0, in.now);

    const bool feedback_fresh = in.feedback_ms != 0 && in.now - in.feedback_ms <= FEEDBACK_FRESH_MS;
    if (this->watts_ == 0 && !feedback_fresh)
      return 0;
    if (this->watts_ == 0 && this->has_heated_ && in.now - this->last_change_ < MIN_OFF_MS)
      return 0;
    const int want = error >= 2.0f ? 2200 : error >= 1.0f ? 1300 : 900;
    if (this->watts_ != 0 && in.now - this->last_change_ < STAGE_HOLD_MS)
      return this->watts_;
    return this->apply_(want, in.now);
  }

 protected:
  int apply_(int watts, uint32_t now) {
    if (watts != this->watts_) {
      this->watts_ = watts;
      this->last_change_ = now;
      this->has_heated_ = true;
    }
    return watts;
  }

  uint32_t feedback_timeout_{30000};
  uint32_t on_since_{0};
  uint32_t last_change_{0};
  int watts_{0};
  bool was_on_{false};
  bool demand_{false};
  bool has_heated_{false};
  bool fault_{false};
};

}  // namespace esphome::mi_heater_mc2a
