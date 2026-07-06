from esphome import automation
import esphome.codegen as cg
from esphome.components import uart
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_ON_TAG, CONF_ON_TAG_REMOVED, CONF_POWER, CONF_TIMEOUT, CONF_TRIGGER_ID

CODEOWNERS = ["@sebastian"]
DEPENDENCIES = ["uart"]
AUTO_LOAD = ["binary_sensor", "text_sensor", "sensor"]
MULTI_CONF = True

CONF_JRD4035_ID = "jrd4035_id"
CONF_REGION = "region"

jrd4035_ns = cg.esphome_ns.namespace("jrd4035")
JRD4035Component = jrd4035_ns.class_("JRD4035Component", cg.Component, uart.UARTDevice)
JRD4035TagTrigger = jrd4035_ns.class_(
    "JRD4035TagTrigger", automation.Trigger.template(cg.std_string, cg.int8)
)
JRD4035TagRemovedTrigger = jrd4035_ns.class_(
    "JRD4035TagRemovedTrigger", automation.Trigger.template(cg.std_string)
)
Region = jrd4035_ns.enum("Region", is_class=True)

REGIONS = {
    "china_900mhz": Region.CHINA_900MHZ,
    "china_800mhz": Region.CHINA_800MHZ,
    "america": Region.AMERICA,
    "europe": Region.EUROPE,
    "south_korea": Region.SOUTH_KOREA,
}

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(JRD4035Component),
            cv.Optional(CONF_REGION): cv.enum(REGIONS, lower=True),
            # Per M5Stack's reference example, the JRD-4035 module supports up to 26dBm.
            cv.Optional(CONF_POWER, default=26): cv.float_range(min=0, max=26),
            cv.Optional(CONF_TIMEOUT, default="1500ms"): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_ON_TAG): automation.validate_automation(
                {
                    cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(JRD4035TagTrigger),
                }
            ),
            cv.Optional(CONF_ON_TAG_REMOVED): automation.validate_automation(
                {
                    cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(JRD4035TagRemovedTrigger),
                }
            ),
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
    .extend(uart.UART_DEVICE_SCHEMA)
)

FINAL_VALIDATE_SCHEMA = uart.final_validate_device_schema(
    "jrd4035", baud_rate=115200, require_tx=True, require_rx=True
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)

    if (region := config.get(CONF_REGION)) is not None:
        cg.add(var.set_region(region))
    cg.add(var.set_tx_power_dbm(config[CONF_POWER]))
    cg.add(var.set_tag_timeout(config[CONF_TIMEOUT]))

    for conf in config.get(CONF_ON_TAG, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID])
        cg.add(var.register_on_tag_trigger(trigger))
        await automation.build_automation(trigger, [(cg.std_string, "x"), (cg.int8, "rssi")], conf)

    for conf in config.get(CONF_ON_TAG_REMOVED, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID])
        cg.add(var.register_on_tag_removed_trigger(trigger))
        await automation.build_automation(trigger, [(cg.std_string, "x")], conf)
