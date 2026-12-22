#include "soft_bus.h"
#include "esphome/core/log.h"

namespace esphome::mi_heater_mc2a {

static constexpr uint32_t HALF_BIT_US = 8;
static constexpr uint32_t ACK_TIMEOUT_US = 200;

void SoftBus::setup() {
  this->data_->setup();
  this->data_->pin_mode(gpio::FLAG_INPUT | gpio::FLAG_OUTPUT | gpio::FLAG_OPEN_DRAIN | gpio::FLAG_PULLUP);
  this->data_->digital_write(true);
  this->clock_->setup();
  if (this->clock2_ != nullptr)
    this->clock2_->setup();
  this->clock_level_(true);
}

void SoftBus::clock_level_(bool level) {
  this->clock_->digital_write(level);
  if (this->clock2_ != nullptr)
    this->clock2_->digital_write(level);
  delayMicroseconds(HALF_BIT_US);
}

// Data only has a weak pull-up, so it rises slowly. It must settle before the clock
// goes high: an edge while the clock is high means start or stop on this bus.
void SoftBus::data_level_(bool level) {
  this->data_->digital_write(level);
  delayMicroseconds(HALF_BIT_US);
}

void SoftBus::start_() {
  this->data_level_(true);
  this->clock_level_(true);
  this->data_level_(false);
  this->clock_level_(false);
}

void SoftBus::stop_() {
  this->data_level_(false);
  this->clock_level_(true);
  this->data_level_(true);
}

bool SoftBus::write_byte_(uint8_t value) {
  for (uint8_t mask = 0x80; mask != 0; mask >>= 1) {
    this->data_level_((value & mask) != 0);
    this->clock_level_(true);
    this->clock_level_(false);
  }
  this->data_level_(true);
  this->clock_level_(true);
  // The stock firmware also waits here: the touch chip may acknowledge late
  bool ack = !this->data_->digital_read();
  for (uint32_t waited = 0; !ack && waited < ACK_TIMEOUT_US; waited += 5) {
    delayMicroseconds(5);
    ack = !this->data_->digital_read();
  }
  this->clock_level_(false);
  return ack;
}

uint8_t SoftBus::read_byte_nack_() {
  uint8_t value = 0;
  this->data_level_(true);
  for (uint8_t i = 0; i < 8; i++) {
    this->clock_level_(true);
    value = (value << 1) | (this->data_->digital_read() ? 1 : 0);
    this->clock_level_(false);
  }
  // Data stays released: the ninth clock is our NACK
  this->clock_level_(true);
  this->clock_level_(false);
  return value;
}

bool SoftBus::write(uint8_t address, const uint8_t *data, size_t len) {
  this->start_();
  bool ok = this->write_byte_(address << 1);
  for (size_t i = 0; ok && i < len; i++)
    ok = this->write_byte_(data[i]);
  this->stop_();
  return ok;
}

bool SoftBus::read_register(uint8_t address, uint8_t reg, uint8_t *value) {
  if (!this->write(address, &reg, 1))
    return false;
  this->start_();
  const bool ok = this->write_byte_((address << 1) | 1);
  if (ok)
    *value = this->read_byte_nack_();
  this->stop_();
  return ok;
}

void SoftBus::dump(const char *tag, const char *name) const {
  ESP_LOGCONFIG(tag, "  %s: data GPIO%u, clock GPIO%u%s", name, this->data_->get_pin(), this->clock_->get_pin(),
                this->clock2_ != nullptr ? " + second clock" : "");
}

}  // namespace esphome::mi_heater_mc2a
