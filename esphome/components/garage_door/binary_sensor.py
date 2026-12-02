import esphome.codegen as cg
from esphome.components import binary_sensor
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_DIAGNOSTIC

from . import CONF_GARAGE_DOOR_ID, GarageDoorComponent

DEPENDENCIES = ["garage_door"]

CONF_PE_BEAM_INSTALLED = "pe_beam_installed"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_GARAGE_DOOR_ID): cv.use_id(GarageDoorComponent),
        cv.Optional(CONF_PE_BEAM_INSTALLED): binary_sensor.binary_sensor_schema(
            icon="mdi:laser-pointer",
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_GARAGE_DOOR_ID])

    if pe_conf := config.get(CONF_PE_BEAM_INSTALLED):
        var = await binary_sensor.new_binary_sensor(pe_conf)
        cg.add(hub.set_pe_beam_binary_sensor(var))
