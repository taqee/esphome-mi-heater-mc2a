#include "mi_heater_mc2a.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#ifdef USE_API
#include "esphome/components/api/api_server.h"
#endif
#ifdef USE_WIFI
#include "esphome/components/wifi/wifi_component.h"
#endif

namespace esphome::mi_heater_mc2a {

static const char *const TAG = "mi_heater_mc2a";

static constexpr float MIN_TARGET = 18.0f;
static constexpr float MAX_TARGET = 28.0f;
static constexpr float DEFAULT_TARGET = 22.0f;
static constexpr uint32_t HOUR_MS = 3600000;
static constexpr uint32_t ROOM_SENSOR_GRACE_MS = 300000;  // e.g. while Home Assistant restarts

// CSK05T touch controller
static constexpr uint8_t TOUCH_ADDRESS = 0x15;
static constexpr uint8_t TOUCH_REG_ENABLE = 0x1F;
static constexpr uint8_t TOUCH_REG_KEYS = 0x22;
static constexpr uint8_t KEY_TEMPERATURE = 0x01;
static constexpr uint8_t KEY_TIMER = 0x02;
static constexpr uint8_t KEY_POWER = 0x04;
static constexpr uint8_t KEY_BRIGHTNESS = 0x08;
static constexpr uint8_t TOUCH_MAX_ERRORS = 40;

// TM1650 LED driver
static constexpr uint8_t LED_CONTROL_ADDRESS = 0x24;
static constexpr uint8_t LED_DATA_ADDRESS = 0x34;

void MiHeater::setup() {
  // Relays first, before anything that could fail
  this->relay_900_->setup();
  this->relay_1300_->setup();
  this->write_relays_(0);

  this->touch_reset_->setup();
  this->touch_bus_.setup();
  this->led_bus_.setup();

  this->temperature_->add_on_state_callback([this](float state) {
    this->temperature_ms_ = millis();
    this->own_temperature_ = state;
    this->publish_climate_();
  });
  if (this->room_ != nullptr)
    this->room_->add_on_state_callback([this](float state) { this->publish_climate_(); });
  this->feedback_->add_on_state_callback([this](float state) {
    if (feedback_valid(state))
      this->feedback_ms_ = millis();
  });

  // Keep the last target, but never resume heating after a power cut or reboot
  this->target_temperature = DEFAULT_TARGET;
  auto restored = this->restore_state_();
  if (restored.has_value() && restored->target_temperature >= MIN_TARGET && restored->target_temperature <= MAX_TARGET)
    this->target_temperature = restored->target_temperature;
  this->mode = climate::CLIMATE_MODE_OFF;
  this->action = climate::CLIMATE_ACTION_OFF;

#ifdef USE_OTA_STATE_LISTENER
  ota::get_global_ota_callback()->add_global_state_listener(this);
#endif

  if (this->power_sensor_ != nullptr)
    this->power_sensor_->publish_state(0);
  if (this->fault_sensor_ != nullptr)
    this->fault_sensor_->publish_initial_state(false);
  this->publish_climate_();

  this->init_touch_();
  this->set_interval("heating", 1000, [this]() { this->update_heating_(); });
  this->set_interval("touch", 50, [this]() { this->poll_touch_(); });
  this->set_interval("leds", 500, [this]() { this->update_leds_(); });
}

void MiHeater::dump_config() {
  LOG_CLIMATE("", "Mi Heater mc2a", this);
  LOG_PIN("  Relay 900 W: ", this->relay_900_);
  LOG_PIN("  Relay 1300 W: ", this->relay_1300_);
  LOG_PIN("  Touch reset: ", this->touch_reset_);
  this->touch_bus_.dump(TAG, "Touch bus");
  this->led_bus_.dump(TAG, "LED bus");
  ESP_LOGCONFIG(TAG, "  Touch controller: %s", this->touch_ready_ ? "OK" : "NOT RESPONDING");
}

void MiHeater::on_shutdown() { this->write_relays_(0); }

#ifdef USE_OTA_STATE_LISTENER
void MiHeater::on_ota_global_state(ota::OTAState state, float progress, uint8_t error, ota::OTAComponent *component) {
  // An update blocks the main loop, so protection would not run: heating must be off
  if (state == ota::OTA_STARTED || state == ota::OTA_IN_PROGRESS || state == ota::OTA_COMPLETED) {
    this->ota_running_ = true;
    this->write_relays_(0);
  } else {
    this->ota_running_ = false;
  }
}
#endif

climate::ClimateTraits MiHeater::traits() {
  auto traits = climate::ClimateTraits();
  traits.add_feature_flags(climate::CLIMATE_SUPPORTS_CURRENT_TEMPERATURE | climate::CLIMATE_SUPPORTS_ACTION);
  traits.set_supported_modes({climate::CLIMATE_MODE_OFF, climate::CLIMATE_MODE_HEAT});
  traits.set_visual_min_temperature(MIN_TARGET);
  traits.set_visual_max_temperature(MAX_TARGET);
  traits.set_visual_temperature_step(1.0f);
  return traits;
}

void MiHeater::control(const climate::ClimateCall &call) {
  auto target = call.get_target_temperature();
  if (target.has_value())
    this->target_temperature = *target;
  auto mode = call.get_mode();
  if (mode.has_value()) {
    this->mode = *mode;
    if (!this->is_on_())
      this->set_off_timer(0);
  }
  this->update_heating_();
  this->publish_climate_();
  this->beep();  // also confirms commands from Home Assistant
}

void MiHeater::set_power_(bool on) {
  auto call = this->make_call();
  call.set_mode(on ? climate::CLIMATE_MODE_HEAT : climate::CLIMATE_MODE_OFF);
  call.perform();
}

void MiHeater::update_heating_() {
  const uint32_t now = millis();
  if (this->timer_length_ != 0 && now - this->timer_start_ >= this->timer_length_) {
    this->timer_length_ = 0;
    this->mode = climate::CLIMATE_MODE_OFF;
  }
  const uint8_t hours = this->timer_hours_left_();
  if (hours != this->published_hours_) {
    this->published_hours_ = hours;
    if (this->off_timer_ != nullptr)
      this->off_timer_->publish_state(hours);
  }

  const bool had_fault = this->logic_.fault();
  const int old_watts = this->logic_.watts();
  const int watts = this->logic_.update({
      .now = now,
      .on = this->is_on_() && !this->ota_running_,
      .target = this->target_temperature,
      .temperature = this->own_temperature_,
      .room = this->room_temperature_(),
      .temperature_ms = this->temperature_ms_,
      .feedback_ms = this->feedback_ms_,
  });
  // Written on every pass, like the stock firmware, not only on changes
  this->write_relays_(watts);

  if (this->logic_.fault() && !had_fault)
    ESP_LOGE(TAG, "No feedback from the power board: heating locked out until the fault is reset");
  if (this->fault_sensor_ != nullptr)
    this->fault_sensor_->publish_state(this->logic_.fault() || std::isnan(this->own_temperature_));
  if (watts != old_watts) {
    ESP_LOGD(TAG, "Heating power %d W", watts);
    if (this->power_sensor_ != nullptr)
      this->power_sensor_->publish_state(watts);
  }

  const auto action = !this->is_on_() ? climate::CLIMATE_ACTION_OFF
                      : watts > 0     ? climate::CLIMATE_ACTION_HEATING
                                      : climate::CLIMATE_ACTION_IDLE;
  if (action != this->action)
    this->publish_climate_();
}

void MiHeater::write_relays_(int watts) {
  this->relay_900_->digital_write(watts == 900 || watts == 2200);
  this->relay_1300_->digital_write(watts == 1300 || watts == 2200);
}

float MiHeater::room_temperature_() {
  if (this->room_ == nullptr || !this->room_->has_state())
    return NAN;
#ifdef USE_API
  // A sensor imported from Home Assistant keeps its last value when the connection is lost
  if (api::global_api_server != nullptr && api::global_api_server->is_connected_with_state_subscription())
    this->connected_ms_ = millis();
  if (millis() - this->connected_ms_ > ROOM_SENSOR_GRACE_MS)
    return NAN;
#endif
  return this->room_->state;
}

void MiHeater::publish_climate_() {
  this->current_temperature = control_temperature(this->own_temperature_, this->room_temperature_());
  this->action = !this->is_on_()               ? climate::CLIMATE_ACTION_OFF
                 : this->logic_.watts() > 0    ? climate::CLIMATE_ACTION_HEATING
                                               : climate::CLIMATE_ACTION_IDLE;
  this->publish_state();
}

void MiHeater::set_off_timer(uint8_t hours) {
  // The timer only makes sense while the heater is on
  this->timer_length_ = this->is_on_() ? hours * HOUR_MS : 0;
  this->timer_start_ = millis();
  this->published_hours_ = this->timer_hours_left_();
  if (this->off_timer_ != nullptr)
    this->off_timer_->publish_state(this->published_hours_);
}

uint8_t MiHeater::timer_hours_left_() const {
  if (this->timer_length_ == 0)
    return 0;
  const uint32_t elapsed = millis() - this->timer_start_;
  if (elapsed >= this->timer_length_)
    return 0;
  return (this->timer_length_ - elapsed + HOUR_MS - 1) / HOUR_MS;
}

void MiHeater::reset_fault() {
  // Always comes back switched off: heating again is a separate, deliberate step
  this->logic_.reset_fault();
  this->set_power_(false);
}

// Same reset pulse, delays and register values as the stock firmware
void MiHeater::init_touch_() {
  this->touch_ready_ = false;
  this->touch_errors_ = 0;
  this->touch_reset_->digital_write(false);
  // Each step schedules the next, so a slow boot cannot run them back to back
  this->set_timeout("touch_init", 20, [this]() {
    this->touch_reset_->digital_write(true);
    this->set_timeout("touch_init", 120, [this]() {
      const uint8_t disable[] = {TOUCH_REG_ENABLE, 0x00};
      this->touch_bus_.write(TOUCH_ADDRESS, disable, sizeof(disable));
      this->set_timeout("touch_init", 30, [this]() { this->configure_touch_(); });
    });
  });
}

void MiHeater::configure_touch_() {
  static const uint8_t KEYS[] = {0x14, 0x0F};
  static const uint8_t SENSITIVITY[] = {0x18, 0x06, 0xFF, 0x40, 0xC8, 0x90, 0x01, 0x8C};
  static const uint8_t R65[] = {0x65, 0x02};
  static const uint8_t R13[] = {0x13, 0x04};
  static const uint8_t R61[] = {0x61, 0x20};
  static const uint8_t ENABLE[] = {TOUCH_REG_ENABLE, 0x01};
  auto &bus = this->touch_bus_;
  bool ok = bus.write(TOUCH_ADDRESS, KEYS, sizeof(KEYS));
  ok = bus.write(TOUCH_ADDRESS, SENSITIVITY, sizeof(SENSITIVITY)) && ok;
  ok = bus.write(TOUCH_ADDRESS, R65, sizeof(R65)) && ok;
  ok = bus.write(TOUCH_ADDRESS, R13, sizeof(R13)) && ok;
  ok = bus.write(TOUCH_ADDRESS, R61, sizeof(R61)) && ok;
  ok = bus.write(TOUCH_ADDRESS, ENABLE, sizeof(ENABLE)) && ok;
  uint8_t enabled = 0;
  ok = ok && bus.read_register(TOUCH_ADDRESS, TOUCH_REG_ENABLE, &enabled) && enabled == 1;
  if (ok) {
    ESP_LOGI(TAG, "Touch controller ready");
    this->touch_ready_ = true;
  } else {
    ESP_LOGW(TAG, "Touch controller did not respond (data line %s), retrying in 10 s",
             bus.idle_high() ? "high" : "stuck low");
    this->set_timeout("touch_retry", 10000, [this]() { this->init_touch_(); });
  }
}

void MiHeater::poll_touch_() {
  if (!this->touch_ready_)
    return;
  uint8_t keys;
  if (!this->touch_bus_.read_register(TOUCH_ADDRESS, TOUCH_REG_KEYS, &keys)) {
    if (++this->touch_errors_ > TOUCH_MAX_ERRORS)
      this->init_touch_();
    return;
  }
  this->touch_errors_ = 0;
  if (keys >= 0x10)  // stock firmware discards these readings too
    return;
  // Two equal readings in a row count as a real change
  const bool steady = keys == this->key_last_;
  this->key_last_ = keys;
  if (!steady || keys == this->key_stable_)
    return;
  const bool from_idle = this->key_stable_ == 0;
  this->key_stable_ = keys;
  if (from_idle)
    this->handle_key_(keys);
}

void MiHeater::handle_key_(uint8_t key) {
  const bool on = this->is_on_();
  // With the child lock on, switching OFF always stays possible
  if (this->child_lock_ != nullptr && this->child_lock_->state && !(key == KEY_POWER && on))
    return;

  if (key == KEY_POWER) {
    this->set_power_(!on);
  } else if (key == KEY_TEMPERATURE && on) {
    const float next = this->target_temperature + 2.0f;
    auto call = this->make_call();
    call.set_target_temperature(next > MAX_TARGET ? MIN_TARGET : next);
    call.perform();
  } else if (key == KEY_TIMER && on) {
    const uint8_t hours = this->timer_hours_left_();
    this->set_off_timer(hours == 0 ? 1 : hours <= 2 ? 3 : hours <= 4 ? 5 : hours <= 8 ? 9 : 0);
  } else if (key == KEY_BRIGHTNESS && this->panel_leds_ != nullptr) {
    this->panel_leds_->toggle();
  } else {
    return;  // two keys at once, or a key that does nothing now
  }
  this->beep();
  this->update_leds_();
}

void MiHeater::update_leds_() {
  this->blink_ = !this->blink_;
  uint8_t led[4] = {0, 0, 0, 0};
  const bool lights = this->panel_leds_ == nullptr || this->panel_leds_->state;
#ifdef USE_WIFI
  // Steady when connected, blinking when not, also while the heater is off or in fault
  if (lights && wifi::global_wifi_component != nullptr &&
      (wifi::global_wifi_component->is_connected() || this->blink_))
    led[3] |= 0x02;
#endif
  if (this->logic_.fault()) {
    if (this->blink_)
      led[1] = 0x01;
  } else if (this->is_on_()) {
    led[1] |= 0x01;  // power: stays on without the panel lights, like the stock firmware
  }
  if (this->is_on_() && lights && !this->logic_.fault()) {
    const int target = static_cast<int>(this->target_temperature);
    if (target <= 18) {
      led[1] |= 0x08;
    } else if (target <= 20) {
      led[1] |= 0x10;
    } else if (target <= 22) {
      led[1] |= 0x20;
    } else if (target <= 24) {
      led[0] |= 0x08;
    } else if (target <= 26) {
      led[0] |= 0x10;
    } else {
      led[0] |= 0x20;
    }
    const uint8_t hours = this->timer_hours_left_();
    if (hours >= 9) {
      led[2] |= 0x07;
    } else if (hours >= 5) {
      led[2] |= 0x02;
    } else if (hours >= 3) {
      led[2] |= 0x04;
    } else if (hours >= 1) {
      led[2] |= 0x01;
    }
  }
  const uint8_t display_on = 0x01;  // full brightness
  if (!this->led_bus_.write(LED_CONTROL_ADDRESS, &display_on, 1))
    return;
  for (uint8_t i = 0; i < 4; i++)
    this->led_bus_.write(LED_DATA_ADDRESS + i, &led[i], 1);
}

void MiHeater::beep() {
  if (this->buzzer_ == nullptr || (this->buzzer_switch_ != nullptr && !this->buzzer_switch_->state))
    return;
  this->buzzer_->set_level(0.2f);
  this->set_timeout("beep", 60, [this]() { this->buzzer_->set_level(0.0f); });
}

}  // namespace esphome::mi_heater_mc2a
