#pragma once
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/button/button.h"
#include "esphome/components/climate/climate.h"
#include "esphome/components/number/number.h"
#include "esphome/components/output/float_output.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/switch/switch.h"
#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#ifdef USE_OTA_STATE_LISTENER
#include "esphome/components/ota/ota_backend.h"
#endif
#include "heater_logic.h"
#include "soft_bus.h"

namespace esphome::mi_heater_mc2a {

class MiHeater final : public climate::Climate,
                       public Component
#ifdef USE_OTA_STATE_LISTENER
    ,
                       public ota::OTAGlobalStateListener
#endif
{
 public:
  void setup() override;
  void dump_config() override;
  void on_shutdown() override;
  float get_setup_priority() const override { return setup_priority::HARDWARE; }
#ifdef USE_OTA_STATE_LISTENER
  void on_ota_global_state(ota::OTAState state, float progress, uint8_t error, ota::OTAComponent *component) override;
#endif

  void set_relay_900_pin(GPIOPin *pin) { this->relay_900_ = pin; }
  void set_relay_1300_pin(GPIOPin *pin) { this->relay_1300_ = pin; }
  void set_touch_reset_pin(GPIOPin *pin) { this->touch_reset_ = pin; }
  SoftBus &get_touch_bus() { return this->touch_bus_; }
  SoftBus &get_led_bus() { return this->led_bus_; }
  void set_temperature_sensor(sensor::Sensor *s) { this->temperature_ = s; }
  void set_room_sensor(sensor::Sensor *s) { this->room_ = s; }
  void set_feedback_sensor(sensor::Sensor *s) { this->feedback_ = s; }
  void set_buzzer(output::FloatOutput *out) { this->buzzer_ = out; }
  void set_feedback_timeout(uint32_t ms) { this->logic_.set_feedback_timeout(ms); }

  void set_power_sensor(sensor::Sensor *s) { this->power_sensor_ = s; }
  void set_fault_sensor(binary_sensor::BinarySensor *s) { this->fault_sensor_ = s; }
  void set_child_lock_switch(switch_::Switch *s) { this->child_lock_ = s; }
  void set_panel_leds_switch(switch_::Switch *s) { this->panel_leds_ = s; }
  void set_buzzer_switch(switch_::Switch *s) { this->buzzer_switch_ = s; }
  void set_off_timer_number(number::Number *n) { this->off_timer_ = n; }

  void set_off_timer(uint8_t hours);
  void reset_fault();
  void beep();

 protected:
  climate::ClimateTraits traits() override;
  void control(const climate::ClimateCall &call) override;

  bool is_on_() const { return this->mode == climate::CLIMATE_MODE_HEAT; }
  void set_power_(bool on);
  void update_heating_();
  void write_relays_(int watts);
  void publish_climate_();
  float room_temperature_();
  uint8_t timer_hours_left_() const;

  void init_touch_();
  void configure_touch_();
  void poll_touch_();
  void handle_key_(uint8_t key);
  void update_leds_();

  HeaterLogic logic_;
  SoftBus touch_bus_;
  SoftBus led_bus_;
  GPIOPin *relay_900_{nullptr};
  GPIOPin *relay_1300_{nullptr};
  GPIOPin *touch_reset_{nullptr};
  sensor::Sensor *temperature_{nullptr};
  sensor::Sensor *room_{nullptr};
  sensor::Sensor *feedback_{nullptr};
  output::FloatOutput *buzzer_{nullptr};
  sensor::Sensor *power_sensor_{nullptr};
  binary_sensor::BinarySensor *fault_sensor_{nullptr};
  switch_::Switch *child_lock_{nullptr};
  switch_::Switch *panel_leds_{nullptr};
  switch_::Switch *buzzer_switch_{nullptr};
  number::Number *off_timer_{nullptr};

  float own_temperature_{NAN};
  uint32_t temperature_ms_{0};
  uint32_t connected_ms_{0};
  uint32_t feedback_ms_{0};
  uint32_t timer_start_{0};
  uint32_t timer_length_{0};  // 0 = no timer
  uint8_t published_hours_{0xFF};
  uint8_t touch_errors_{0};
  uint8_t key_last_{0};
  uint8_t key_stable_{0};
  bool touch_ready_{false};
  bool blink_{false};
  bool ota_running_{false};
};

class MiHeaterSwitch final : public switch_::Switch, public Component {
 public:
  void setup() override { this->publish_state(this->get_initial_state_with_restore_mode().value_or(false)); }
  float get_setup_priority() const override { return setup_priority::HARDWARE; }

 protected:
  void write_state(bool state) override { this->publish_state(state); }
};

class MiHeaterTimer final : public number::Number, public Parented<MiHeater> {
 protected:
  void control(float value) override {
    this->parent_->set_off_timer(static_cast<uint8_t>(value));
    this->parent_->beep();
  }
};

class MiHeaterResetButton final : public button::Button, public Parented<MiHeater> {
 protected:
  void press_action() override { this->parent_->reset_fault(); }
};

}  // namespace esphome::mi_heater_mc2a
