import esphome.codegen as cg
from esphome.components import switch
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_CONFIG

from . import CONF_GARAGE_DOOR_ID, GarageDoorComponent, garage_door_ns

DEPENDENCIES = ["garage_door"]

CONF_COURTESY_LIGHT = "courtesy_light"
CONF_AUTO_CLOSE = "auto_close"

CourtesyLightSwitch = garage_door_ns.class_(
    "CourtesyLightSwitch", switch.Switch, cg.Parented.template(GarageDoorComponent)
)
AutoCloseSwitch = garage_door_ns.class_(
    "AutoCloseSwitch", switch.Switch, cg.Parented.template(GarageDoorComponent)
)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_GARAGE_DOOR_ID): cv.use_id(GarageDoorComponent),
        cv.Optional(CONF_COURTESY_LIGHT): switch.switch_schema(
            CourtesyLightSwitch,
            icon="mdi:lightbulb",
        ),
        cv.Optional(CONF_AUTO_CLOSE): switch.switch_schema(
            AutoCloseSwitch,
            icon="mdi:garage-alert",
            entity_category=ENTITY_CATEGORY_CONFIG,
        ),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_GARAGE_DOOR_ID])

    if light_conf := config.get(CONF_COURTESY_LIGHT):
        var = await switch.new_switch(light_conf)
        await cg.register_parented(var, config[CONF_GARAGE_DOOR_ID])
        cg.add(hub.set_courtesy_light_switch(var))

    if autoclose_conf := config.get(CONF_AUTO_CLOSE):
        var = await switch.new_switch(autoclose_conf)
        await cg.register_parented(var, config[CONF_GARAGE_DOOR_ID])
        cg.add(hub.set_auto_close_switch(var))
