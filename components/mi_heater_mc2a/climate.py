from esphome import pins
import esphome.codegen as cg
from esphome.components import climate, output, sensor
import esphome.config_validation as cv
from esphome.core import CORE

from . import MiHeater

CONF_BUZZER = "buzzer"
CONF_FEEDBACK_SENSOR = "feedback_sensor"
CONF_FEEDBACK_TIMEOUT = "feedback_timeout"
CONF_LED_CLOCK_PIN = "led_clock_pin"
CONF_LED_DATA_PIN = "led_data_pin"
CONF_RELAY_900_PIN = "relay_900_pin"
CONF_RELAY_1300_PIN = "relay_1300_pin"
CONF_ROOM_SENSOR = "room_sensor"
CONF_TEMPERATURE_SENSOR = "temperature_sensor"
CONF_TOUCH_CLOCK_PIN = "touch_clock_pin"
CONF_TOUCH_CLOCK_PIN_2 = "touch_clock_pin_2"
CONF_TOUCH_DATA_PIN = "touch_data_pin"
CONF_TOUCH_RESET_PIN = "touch_reset_pin"


def _strapping(number):
    return {"number": number, "ignore_strapping_warning": True}


_output = pins.internal_gpio_output_pin_schema

# Every default was read from the stock firmware
CONFIG_SCHEMA = (
    climate.climate_schema(MiHeater)
    .extend(
        {
            cv.Required(CONF_TEMPERATURE_SENSOR): cv.use_id(sensor.Sensor),
            cv.Required(CONF_FEEDBACK_SENSOR): cv.use_id(sensor.Sensor),
            cv.Optional(CONF_ROOM_SENSOR): cv.use_id(sensor.Sensor),
            cv.Optional(CONF_BUZZER): cv.use_id(output.FloatOutput),
            # The stock firmware waits 180 s, so longer than that is not accepted
            cv.Optional(CONF_FEEDBACK_TIMEOUT, default="30s"): cv.All(
                cv.positive_time_period_milliseconds,
                cv.Range(
                    min=cv.TimePeriod(seconds=10), max=cv.TimePeriod(seconds=180)
                ),
            ),
            cv.Optional(CONF_RELAY_900_PIN, default=_strapping("GPIO2")): _output,
            cv.Optional(CONF_RELAY_1300_PIN, default="GPIO4"): _output,
            cv.Optional(CONF_TOUCH_RESET_PIN, default="GPIO27"): _output,
            cv.Optional(CONF_TOUCH_DATA_PIN, default="GPIO14"): _output,
            cv.Optional(CONF_TOUCH_CLOCK_PIN, default="GPIO26"): _output,
            cv.Optional(CONF_TOUCH_CLOCK_PIN_2, default=_strapping("GPIO12")): _output,
            cv.Optional(CONF_LED_DATA_PIN, default="GPIO18"): _output,
            cv.Optional(CONF_LED_CLOCK_PIN, default="GPIO19"): _output,
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = await climate.new_climate(config)
    await cg.register_component(var, config)

    for key, setter in (
        (CONF_RELAY_900_PIN, var.set_relay_900_pin),
        (CONF_RELAY_1300_PIN, var.set_relay_1300_pin),
        (CONF_TOUCH_RESET_PIN, var.set_touch_reset_pin),
        (CONF_TOUCH_DATA_PIN, var.get_touch_bus().set_data_pin),
        (CONF_TOUCH_CLOCK_PIN, var.get_touch_bus().set_clock_pin),
        (CONF_TOUCH_CLOCK_PIN_2, var.get_touch_bus().set_second_clock_pin),
        (CONF_LED_DATA_PIN, var.get_led_bus().set_data_pin),
        (CONF_LED_CLOCK_PIN, var.get_led_bus().set_clock_pin),
    ):
        cg.add(setter(await cg.gpio_pin_expression(config[key])))

    cg.add(
        var.set_temperature_sensor(
            await cg.get_variable(config[CONF_TEMPERATURE_SENSOR])
        )
    )
    cg.add(var.set_feedback_sensor(await cg.get_variable(config[CONF_FEEDBACK_SENSOR])))
    cg.add(var.set_feedback_timeout(config[CONF_FEEDBACK_TIMEOUT]))
    if CONF_ROOM_SENSOR in config:
        cg.add(var.set_room_sensor(await cg.get_variable(config[CONF_ROOM_SENSOR])))
    if CONF_BUZZER in config:
        cg.add(var.set_buzzer(await cg.get_variable(config[CONF_BUZZER])))

    if "ota" in CORE.config:
        from esphome.components import ota

        ota.request_ota_state_listeners()
