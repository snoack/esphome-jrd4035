import esphome.codegen as cg
from esphome.components import sensor
import esphome.config_validation as cv
from esphome.const import (
    DEVICE_CLASS_SIGNAL_STRENGTH,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
    UNIT_DECIBEL_MILLIWATT,
)

from . import CONF_JRD4035_ID, JRD4035Component

DEPENDENCIES = ["jrd4035"]

CONF_LAST_RSSI = "last_rssi"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_JRD4035_ID): cv.use_id(JRD4035Component),
        cv.Optional(CONF_LAST_RSSI): sensor.sensor_schema(
            unit_of_measurement=UNIT_DECIBEL_MILLIWATT,
            accuracy_decimals=0,
            device_class=DEVICE_CLASS_SIGNAL_STRENGTH,
            state_class=STATE_CLASS_MEASUREMENT,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_JRD4035_ID])

    if last_rssi_config := config.get(CONF_LAST_RSSI):
        sens = await sensor.new_sensor(last_rssi_config)
        cg.add(hub.set_last_rssi_sensor(sens))
