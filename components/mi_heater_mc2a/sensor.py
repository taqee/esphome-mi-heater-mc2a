import esphome.codegen as cg
from esphome.components import sensor
import esphome.config_validation as cv
from esphome.const import DEVICE_CLASS_POWER, STATE_CLASS_MEASUREMENT, UNIT_WATT

from . import CONF_MI_HEATER_ID, MiHeater

CONFIG_SCHEMA = sensor.sensor_schema(
    unit_of_measurement=UNIT_WATT,
    accuracy_decimals=0,
    device_class=DEVICE_CLASS_POWER,
    state_class=STATE_CLASS_MEASUREMENT,
).extend({cv.GenerateID(CONF_MI_HEATER_ID): cv.use_id(MiHeater)})


async def to_code(config):
    parent = await cg.get_variable(config[CONF_MI_HEATER_ID])
    cg.add(parent.set_power_sensor(await sensor.new_sensor(config)))
