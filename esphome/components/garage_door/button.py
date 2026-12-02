import esphome.codegen as cg
from esphome.components import button
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_DIAGNOSTIC

from . import CONF_GARAGE_DOOR_ID, GarageDoorComponent, garage_door_ns

DEPENDENCIES = ["garage_door"]

CONF_PARTIAL_OPEN = "partial_open"
CONF_QUERY_STATUS = "query_status"

PartialOpenButton = garage_door_ns.class_(
    "PartialOpenButton", button.Button, cg.Parented.template(GarageDoorComponent)
)
QueryStatusButton = garage_door_ns.class_(
    "QueryStatusButton", button.Button, cg.Parented.template(GarageDoorComponent)
)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_GARAGE_DOOR_ID): cv.use_id(GarageDoorComponent),
        cv.Optional(CONF_PARTIAL_OPEN): button.button_schema(
            PartialOpenButton,
            icon="mdi:garage-open-variant",
        ),
        cv.Optional(CONF_QUERY_STATUS): button.button_schema(
            QueryStatusButton,
            icon="mdi:refresh",
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
    }
)


async def to_code(config):
    if partial_conf := config.get(CONF_PARTIAL_OPEN):
        var = await button.new_button(partial_conf)
        await cg.register_parented(var, config[CONF_GARAGE_DOOR_ID])

    if query_conf := config.get(CONF_QUERY_STATUS):
        var = await button.new_button(query_conf)
        await cg.register_parented(var, config[CONF_GARAGE_DOOR_ID])
