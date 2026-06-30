import esphome.codegen as cg
from esphome.components import binary_sensor
import esphome.config_validation as cv

from . import CONF_JRD4035_ID, JRD4035Component, jrd4035_ns

DEPENDENCIES = ["jrd4035"]

CONF_EPC = "epc"

JRD4035BinarySensor = jrd4035_ns.class_(
    "JRD4035BinarySensor", binary_sensor.BinarySensor
)


def validate_epc(value):
    value = cv.string_strict(value).upper()
    if len(value) == 0 or len(value) % 2 != 0:
        raise cv.Invalid("EPC must be a hex string with an even number of characters")
    try:
        int(value, 16)
    except ValueError as err:
        raise cv.Invalid("EPC must be a hex string (0-9, A-F)") from err
    return value


CONFIG_SCHEMA = binary_sensor.binary_sensor_schema(JRD4035BinarySensor).extend(
    {
        cv.GenerateID(CONF_JRD4035_ID): cv.use_id(JRD4035Component),
        cv.Required(CONF_EPC): validate_epc,
    }
)


async def to_code(config):
    var = await binary_sensor.new_binary_sensor(config)
    cg.add(var.set_epc(config[CONF_EPC]))

    hub = await cg.get_variable(config[CONF_JRD4035_ID])
    cg.add(hub.register_binary_sensor(var))
