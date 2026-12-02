import esphome.codegen as cg
from esphome.components import select
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_CONFIG

from . import CONF_GARAGE_DOOR_ID, GarageDoorComponent, garage_door_ns

DEPENDENCIES = ["garage_door"]

CONF_PARTIAL_OPEN_PRESET = "partial_open_preset"
PARTIAL_OPEN_OPTIONS = ["Off", "8 cm", "12 cm"]

PartialOpenPresetSelect = garage_door_ns.class_(
    "PartialOpenPresetSelect", select.Select, cg.Parented.template(GarageDoorComponent)
)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_GARAGE_DOOR_ID): cv.use_id(GarageDoorComponent),
        cv.Optional(CONF_PARTIAL_OPEN_PRESET): select.select_schema(
            PartialOpenPresetSelect,
            icon="mdi:arrow-expand-vertical",
            entity_category=ENTITY_CATEGORY_CONFIG,
        ),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_GARAGE_DOOR_ID])

    if preset_conf := config.get(CONF_PARTIAL_OPEN_PRESET):
        var = await select.new_select(
            preset_conf,
            options=PARTIAL_OPEN_OPTIONS,
        )
        await cg.register_parented(var, config[CONF_GARAGE_DOOR_ID])
        cg.add(hub.set_partial_open_preset_select(var))
