import esphome.codegen as cg
from esphome.components import number
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_CONFIG

from . import CONF_GARAGE_DOOR_ID, GarageDoorComponent, garage_door_ns

DEPENDENCIES = ["garage_door"]

CONF_LED_OFF_DELAY = "led_off_delay"

LedOffDelayNumber = garage_door_ns.class_(
    "LedOffDelayNumber", number.Number, cg.Parented.template(GarageDoorComponent)
)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_GARAGE_DOOR_ID): cv.use_id(GarageDoorComponent),
        cv.Optional(CONF_LED_OFF_DELAY): number.number_schema(
            LedOffDelayNumber,
            unit_of_measurement="min",
            icon="mdi:timer-outline",
            entity_category=ENTITY_CATEGORY_CONFIG,
        ),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_GARAGE_DOOR_ID])

    if delay_conf := config.get(CONF_LED_OFF_DELAY):
        var = await number.new_number(
            delay_conf,
            min_value=1.0,
            max_value=9.0,
            step=1.0,
        )
        await cg.register_parented(var, config[CONF_GARAGE_DOOR_ID])
        cg.add(hub.set_led_off_delay_number(var))
