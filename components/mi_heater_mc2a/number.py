import esphome.codegen as cg
from esphome.components import number
import esphome.config_validation as cv
from esphome.const import UNIT_HOUR

from . import CONF_MI_HEATER_ID, MiHeater, MiHeaterTimer

CONFIG_SCHEMA = number.number_schema(
    MiHeaterTimer,
    unit_of_measurement=UNIT_HOUR,
    icon="mdi:timer-outline",
).extend({cv.GenerateID(CONF_MI_HEATER_ID): cv.use_id(MiHeater)})


async def to_code(config):
    var = await number.new_number(config, min_value=0, max_value=12, step=1)
    await cg.register_parented(var, config[CONF_MI_HEATER_ID])
    parent = await cg.get_variable(config[CONF_MI_HEATER_ID])
    cg.add(parent.set_off_timer_number(var))
