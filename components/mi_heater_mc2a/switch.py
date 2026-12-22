import esphome.codegen as cg
from esphome.components import switch
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_CONFIG

from . import CONF_MI_HEATER_ID, MiHeater, MiHeaterSwitch

CONF_BUZZER = "buzzer"
CONF_CHILD_LOCK = "child_lock"
CONF_PANEL_LEDS = "panel_leds"


def _schema(icon, restore_mode):
    return switch.switch_schema(
        MiHeaterSwitch,
        icon=icon,
        entity_category=ENTITY_CATEGORY_CONFIG,
        default_restore_mode=restore_mode,
    ).extend(cv.COMPONENT_SCHEMA)


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_MI_HEATER_ID): cv.use_id(MiHeater),
        cv.Optional(CONF_CHILD_LOCK): _schema("mdi:lock", "RESTORE_DEFAULT_OFF"),
        cv.Optional(CONF_PANEL_LEDS): _schema("mdi:led-on", "RESTORE_DEFAULT_ON"),
        cv.Optional(CONF_BUZZER): _schema("mdi:volume-high", "RESTORE_DEFAULT_ON"),
    }
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_MI_HEATER_ID])
    for key, setter in (
        (CONF_CHILD_LOCK, parent.set_child_lock_switch),
        (CONF_PANEL_LEDS, parent.set_panel_leds_switch),
        (CONF_BUZZER, parent.set_buzzer_switch),
    ):
        if key in config:
            var = await switch.new_switch(config[key])
            await cg.register_component(var, config[key])
            cg.add(setter(var))
