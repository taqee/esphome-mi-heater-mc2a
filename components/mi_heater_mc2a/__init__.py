import esphome.codegen as cg
from esphome.components import button, climate, number, switch

CODEOWNERS = ["@taqee"]
AUTO_LOAD = ["binary_sensor", "button", "climate", "number", "output", "sensor", "switch"]

CONF_MI_HEATER_ID = "mi_heater_id"

mi_heater_ns = cg.esphome_ns.namespace("mi_heater_mc2a")
MiHeater = mi_heater_ns.class_("MiHeater", climate.Climate, cg.Component)
MiHeaterSwitch = mi_heater_ns.class_("MiHeaterSwitch", switch.Switch, cg.Component)
MiHeaterTimer = mi_heater_ns.class_("MiHeaterTimer", number.Number)
MiHeaterResetButton = mi_heater_ns.class_("MiHeaterResetButton", button.Button)
