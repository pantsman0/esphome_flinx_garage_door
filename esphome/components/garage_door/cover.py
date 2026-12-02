import esphome.codegen as cg
from esphome.components import cover
import esphome.config_validation as cv

from . import CONF_GARAGE_DOOR_ID, GarageDoorComponent, garage_door_ns

DEPENDENCIES = ["garage_door"]

GarageDoorCover = garage_door_ns.class_(
    "GarageDoorCover", cover.Cover, cg.Parented.template(GarageDoorComponent)
)

CONFIG_SCHEMA = cover.cover_schema(
    GarageDoorCover,
    device_class="garage",
).extend(
    {
        cv.GenerateID(CONF_GARAGE_DOOR_ID): cv.use_id(GarageDoorComponent),
    }
)


async def to_code(config):
    var = await cover.new_cover(config)
    await cg.register_parented(var, config[CONF_GARAGE_DOOR_ID])
    hub = await cg.get_variable(config[CONF_GARAGE_DOOR_ID])
    cg.add(hub.set_cover(var))
