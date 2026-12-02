import esphome.codegen as cg
from esphome.components import sensor
import esphome.config_validation as cv
from esphome.const import (
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
)

from . import CONF_GARAGE_DOOR_ID, GarageDoorComponent

DEPENDENCIES = ["garage_door"]

CONF_CYCLES_COMPLETED = "cycles_completed"
CONF_SERVICE_CYCLES_REMAINING = "service_cycles_remaining"
CONF_ENCODER_POSITION = "encoder_position"
CONF_MOTOR_LOAD = "motor_load"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_GARAGE_DOOR_ID): cv.use_id(GarageDoorComponent),
        cv.Optional(CONF_CYCLES_COMPLETED): sensor.sensor_schema(
            accuracy_decimals=0,
            state_class=STATE_CLASS_TOTAL_INCREASING,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            icon="mdi:counter",
        ),
        cv.Optional(CONF_SERVICE_CYCLES_REMAINING): sensor.sensor_schema(
            accuracy_decimals=0,
            state_class=STATE_CLASS_MEASUREMENT,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            icon="mdi:wrench-clock",
        ),
        cv.Optional(CONF_ENCODER_POSITION): sensor.sensor_schema(
            accuracy_decimals=0,
            state_class=STATE_CLASS_MEASUREMENT,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            icon="mdi:ruler",
        ),
        cv.Optional(CONF_MOTOR_LOAD): sensor.sensor_schema(
            accuracy_decimals=0,
            state_class=STATE_CLASS_MEASUREMENT,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            icon="mdi:gauge",
        ),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_GARAGE_DOOR_ID])

    if conf := config.get(CONF_CYCLES_COMPLETED):
        var = await sensor.new_sensor(conf)
        cg.add(hub.set_cycles_completed_sensor(var))

    if conf := config.get(CONF_SERVICE_CYCLES_REMAINING):
        var = await sensor.new_sensor(conf)
        cg.add(hub.set_service_cycles_remaining_sensor(var))

    if conf := config.get(CONF_ENCODER_POSITION):
        var = await sensor.new_sensor(conf)
        cg.add(hub.set_encoder_position_sensor(var))

    if conf := config.get(CONF_MOTOR_LOAD):
        var = await sensor.new_sensor(conf)
        cg.add(hub.set_motor_load_sensor(var))
