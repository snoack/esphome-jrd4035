import esphome.codegen as cg
from esphome.components import text_sensor
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_DIAGNOSTIC, ICON_FINGERPRINT

from . import CONF_JRD4035_ID, JRD4035Component

DEPENDENCIES = ["jrd4035"]

CONF_LAST_EPC = "last_epc"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_JRD4035_ID): cv.use_id(JRD4035Component),
        cv.Optional(CONF_LAST_EPC): text_sensor.text_sensor_schema(
            icon=ICON_FINGERPRINT,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_JRD4035_ID])

    if last_epc_config := config.get(CONF_LAST_EPC):
        sens = await text_sensor.new_text_sensor(last_epc_config)
        cg.add(hub.set_last_epc_text_sensor(sens))
