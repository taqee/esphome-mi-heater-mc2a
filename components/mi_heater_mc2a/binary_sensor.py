import esphome.codegen as cg
from esphome.components import binary_sensor
import esphome.config_validation as cv
from esphome.const import DEVICE_CLASS_PROBLEM

from . import CONF_MI_HEATER_ID, MiHeater

CONFIG_SCHEMA = binary_sensor.binary_sensor_schema(
    device_class=DEVICE_CLASS_PROBLEM,
).extend({cv.GenerateID(CONF_MI_HEATER_ID): cv.use_id(MiHeater)})


async def to_code(config):
    parent = await cg.get_variable(config[CONF_MI_HEATER_ID])
    cg.add(parent.set_fault_sensor(await binary_sensor.new_binary_sensor(config)))
