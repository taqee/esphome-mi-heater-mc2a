#pragma once
#include "esphome/core/hal.h"

namespace esphome::mi_heater_mc2a {

// Bit-banged two-wire bus. The stock firmware clocks the touch chip on two GPIOs at
// once (26 and 12), which hardware I2C cannot do, so both are driven here as well.
class SoftBus {
 public:
  void set_data_pin(InternalGPIOPin *pin) { this->data_ = pin; }
  void set_clock_pin(InternalGPIOPin *pin) { this->clock_ = pin; }
  void set_second_clock_pin(InternalGPIOPin *pin) { this->clock2_ = pin; }

  void setup();
  // Address is 7-bit. Both return false when the chip does not acknowledge.
  bool write(uint8_t address, const uint8_t *data, size_t len);
  bool read_register(uint8_t address, uint8_t reg, uint8_t *value);
  // True when the released data line reads high, as it must when nothing talks
  bool idle_high() const { return this->data_->digital_read(); }
  void dump(const char *tag, const char *name) const;

 protected:
  void clock_level_(bool level);
  void data_level_(bool level);
  void start_();
  void stop_();
  bool write_byte_(uint8_t value);
  uint8_t read_byte_nack_();

  InternalGPIOPin *data_{nullptr};
  InternalGPIOPin *clock_{nullptr};
  InternalGPIOPin *clock2_{nullptr};
};

}  // namespace esphome::mi_heater_mc2a
