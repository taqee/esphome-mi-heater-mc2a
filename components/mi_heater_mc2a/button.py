import esphome.codegen as cg
from esphome.components import button
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_CONFIG

from . import CONF_MI_HEATER_ID, MiHeater, MiHeaterResetButton

CONFIG_SCHEMA = button.button_schema(
    MiHeaterResetButton,
    entity_category=ENTITY_CATEGORY_CONFIG,
    icon="mdi:alert-remove",
).extend({cv.GenerateID(CONF_MI_HEATER_ID): cv.use_id(MiHeater)})


async def to_code(config):
    var = await button.new_button(config)
    await cg.register_parented(var, config[CONF_MI_HEATER_ID])
