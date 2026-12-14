import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import text_sensor
from esphome.const import (
    ICON_HEATING_COIL, ICON_FAN, ICON_WATER
)
from . import (
    ComfortzoneComponent,
)
from .const import (
    CONF_COMFORTZONE_ID,
    CONF_COMPRESSOR_ACTIVITY,
    CONF_MODE,
    CONF_FAN_SPEED,
    CONF_HOT_WATER_PRIORITY_SETTING
)

CODEOWNERS = ["@vinnyspb"]
DEPENDENCIES = ["comfortzone"]

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_COMFORTZONE_ID): cv.use_id(ComfortzoneComponent),
        cv.Optional(CONF_COMPRESSOR_ACTIVITY): text_sensor.text_sensor_schema(
            icon=ICON_HEATING_COIL,
        ),
        cv.Optional(CONF_MODE): text_sensor.text_sensor_schema(
            icon=ICON_HEATING_COIL,
        ),
        cv.Optional(CONF_FAN_SPEED): text_sensor.text_sensor_schema(
            icon=ICON_FAN,
        ),
        cv.Optional(CONF_HOT_WATER_PRIORITY_SETTING): text_sensor.text_sensor_schema(
            icon=ICON_WATER,
        ),
    }
)
CONFIG_SCHEMA = CONFIG_SCHEMA.extend({
    cv.Optional("defrost_phase"): text_sensor.text_sensor_schema(icon="mdi:snowflake-melt"),
    cv.Optional("raw_status"): text_sensor.text_sensor_schema(icon="mdi:code-braces"),
    cv.Optional("last_alarm"): text_sensor.text_sensor_schema(icon="mdi:alert-outline"),
    cv.Optional("last_alarm_code"): text_sensor.text_sensor_schema(icon="mdi:code-braces"),
    cv.Optional("last_alarm_time"): text_sensor.text_sensor_schema(icon="mdi:clock-alert-outline"),
    cv.Optional("last_pump_event"): text_sensor.text_sensor_schema(icon="mdi:history"),
    cv.Optional("heater_stages"): text_sensor.text_sensor_schema(icon="mdi:heating-coil"),
    cv.Optional("heater_destination"): text_sensor.text_sensor_schema(icon="mdi:valve"),
    cv.Optional("compressor_allocation"): text_sensor.text_sensor_schema(icon="mdi:transmission-tower"),
    cv.Optional("pump_datetime"): text_sensor.text_sensor_schema(icon="mdi:clock"),
    cv.Optional("last_write_result"): text_sensor.text_sensor_schema(icon="mdi:message-check"),
})

TEXT_SENSORS_INIT = {
    "defrost_phase": "set_defrost_phase_sensor",
    "last_alarm": "set_last_alarm_sensor",
    "last_alarm_code": "set_last_alarm_code_sensor",
    "last_alarm_time": "set_last_alarm_time_sensor",
    "last_pump_event": "set_last_pump_event_sensor",
    "heater_stages": "set_heater_stages_sensor",
    "heater_destination": "set_heater_destination_sensor",
    "compressor_allocation": "set_compressor_allocation_sensor",
    CONF_COMPRESSOR_ACTIVITY: "set_compressor_activity_sensor",
    CONF_MODE: "set_mode_sensor",
    CONF_FAN_SPEED: "set_fan_speed_sensor",
    CONF_HOT_WATER_PRIORITY_SETTING: "set_hot_water_priority_setting_sensor",
}

TEXT_SENSORS_INIT.update({"raw_status": "set_raw_status_sensor", "pump_datetime": "set_pump_datetime_sensor", "last_write_result": "set_last_write_result_sensor"})

async def to_code(config):
    hub = await cg.get_variable(config[CONF_COMFORTZONE_ID])

    for key, funcName in TEXT_SENSORS_INIT.items():
        if key in config:
            sens = await text_sensor.new_text_sensor(config[key])
            cg.add(getattr(hub, funcName)(sens))
