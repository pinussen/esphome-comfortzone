import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor
from esphome.const import (
    ICON_FAN,
    DEVICE_CLASS_PROBLEM,
    ICON_WATER,
    ICON_HEATING_COIL,
    ICON_GRAIN,
    DEVICE_CLASS_POWER,
    DEVICE_CLASS_RUNNING
)
from . import (
    ComfortzoneComponent,
)
from .const import (
    CONF_COMFORTZONE_ID,
    CONF_FILTER_ALARM,
    CONF_HOT_WATER_PRODUCTION,
    CONF_ROOM_HEATING_IN_PROGRESS,
    CONF_ADDITIONAL_POWER_ENABLED,
    CONF_DEFROST_ENABLED,
    CONF_EXTRA_HOT_WATER_SETTING
)

CODEOWNERS = ["@vinnyspb"]
DEPENDENCIES = ["comfortzone"]

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_COMFORTZONE_ID): cv.use_id(ComfortzoneComponent),
        cv.Optional(CONF_FILTER_ALARM): binary_sensor.binary_sensor_schema(
            icon=ICON_FAN,
            device_class=DEVICE_CLASS_PROBLEM,
        ),
        cv.Optional(CONF_HOT_WATER_PRODUCTION): binary_sensor.binary_sensor_schema(
            icon=ICON_WATER,
            device_class=DEVICE_CLASS_RUNNING,
        ),
        cv.Optional(CONF_ROOM_HEATING_IN_PROGRESS): binary_sensor.binary_sensor_schema(
            icon=ICON_HEATING_COIL,
            device_class=DEVICE_CLASS_RUNNING,
        ),
        cv.Optional(CONF_ADDITIONAL_POWER_ENABLED): binary_sensor.binary_sensor_schema(
            icon=ICON_HEATING_COIL,
            device_class=DEVICE_CLASS_POWER,
        ),
        cv.Optional(CONF_DEFROST_ENABLED): binary_sensor.binary_sensor_schema(
            icon=ICON_GRAIN,
            device_class=DEVICE_CLASS_RUNNING,
        ),
        cv.Optional("fireplace_mode"): binary_sensor.binary_sensor_schema(icon="mdi:fireplace"),
        cv.Optional("heating_demand"): binary_sensor.binary_sensor_schema(icon="mdi:radiator"),
        cv.Optional("water_demand"): binary_sensor.binary_sensor_schema(icon="mdi:water-thermometer"),
        cv.Optional("water_compressor_request"): binary_sensor.binary_sensor_schema(icon="mdi:water-boiler"),
        cv.Optional("water_output"): binary_sensor.binary_sensor_schema(icon="mdi:valve"),
        cv.Optional("compressor_output"): binary_sensor.binary_sensor_schema(icon="mdi:engine"),
        cv.Optional("cold_weather"): binary_sensor.binary_sensor_schema(icon="mdi:snowflake-thermometer"),
        cv.Optional("day_period"): binary_sensor.binary_sensor_schema(icon="mdi:weather-sunny"),
        cv.Optional("scheduled_start"): binary_sensor.binary_sensor_schema(icon="mdi:calendar-clock"),
        cv.Optional("suspected_alarm_stop"): binary_sensor.binary_sensor_schema(
            icon="mdi:alert-circle-outline", device_class="problem",
        ),
        cv.Optional("electric_heater_only"): binary_sensor.binary_sensor_schema(
            icon="mdi:heating-coil", device_class="running",
        ),
        cv.Optional("alarm_log_fresh"): binary_sensor.binary_sensor_schema(
            icon="mdi:clipboard-clock-outline", device_class="connectivity",
        ),
        cv.Optional(CONF_EXTRA_HOT_WATER_SETTING): binary_sensor.binary_sensor_schema(
            icon=ICON_HEATING_COIL,
            device_class=DEVICE_CLASS_POWER,
        ),
    }
)
BINARY_SENSORS_INIT = {
    "heating_demand": "set_heating_demand_sensor",
    "water_demand": "set_water_demand_sensor",
    "water_compressor_request": "set_water_compressor_request_sensor",
    "water_output": "set_water_output_sensor",
    "compressor_output": "set_compressor_output_sensor",
    "cold_weather": "set_cold_weather_sensor",
    "day_period": "set_day_period_sensor",
    "scheduled_start": "set_scheduled_start_sensor",
    "suspected_alarm_stop": "set_suspected_alarm_stop_sensor",
    "electric_heater_only": "set_electric_heater_only_sensor",
    "alarm_log_fresh": "set_alarm_log_fresh_sensor",
    "fireplace_mode": "set_fireplace_mode_sensor",
    CONF_FILTER_ALARM: "set_filter_alarm_sensor",
    CONF_HOT_WATER_PRODUCTION: "set_hot_water_production_sensor",
    CONF_ROOM_HEATING_IN_PROGRESS: "set_room_heating_in_progress_sensor",
    CONF_ADDITIONAL_POWER_ENABLED: "set_additional_power_enabled_sensor",
    CONF_DEFROST_ENABLED: "set_defrost_enabled_sensor",
    CONF_EXTRA_HOT_WATER_SETTING: "set_extra_hot_water_setting_sensor",
}


async def to_code(config):
    hub = await cg.get_variable(config[CONF_COMFORTZONE_ID])

    for key, funcName in BINARY_SENSORS_INIT.items():
        if key in config:
            sens = await binary_sensor.new_binary_sensor(config[key])
            cg.add(getattr(hub, funcName)(sens))
