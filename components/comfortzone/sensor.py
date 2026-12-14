import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor
from esphome import const as esp_const
from esphome.const import (
    DEVICE_CLASS_DURATION,
    STATE_CLASS_TOTAL,
    ICON_FAN,
    UNIT_CELSIUS,
    ICON_THERMOMETER,
    DEVICE_CLASS_TEMPERATURE,
    STATE_CLASS_MEASUREMENT,
    UNIT_HERTZ,
    ICON_POWER,
    DEVICE_CLASS_FREQUENCY,
    UNIT_WATT,
    DEVICE_CLASS_POWER,
    UNIT_KILOWATT_HOURS,
    DEVICE_CLASS_ENERGY,
    UNIT_MINUTE,
    ICON_TIMER,
    UNIT_PERCENT,
    UNIT_KELVIN,
    ICON_HEATING_COIL
)
from . import (
    ComfortzoneComponent,
)
from .const import (
    CONF_COMFORTZONE_ID,
    CONF_FAN_TIME_TO_FILTER_CHANGE,
    CONF_TE0_OUTDOOR_TEMP,
    CONF_TE1_FLOW_WATER,
    CONF_TE2_RETURN_WATER,
    CONF_TE3_INDOOR_TEMP,
    CONF_TE4_HOT_GAS_TEMP,
    CONF_TE5_EXCHANGER_OUT,
    CONF_TE6_EVAPORATOR_IN,
    CONF_TE7_EXHAUST_AIR,
    CONF_TE24_HOT_WATER_TEMP,
    CONF_CURRENT_COMPRESSOR_FREQUENCY,
    CONF_CURRENT_COMPRESSOR_POWER,
    CONF_CURRENT_COMPRESSOR_ADDITIONAL_POWER,
    CONF_CURRENT_COMPRESSOR_TOTAL_POWER,
    CONF_CURRENT_COMPRESSOR_INPUT_POWER,
    CONF_CURRENT_COMPRESSOR_HEATING_INPUT_POWER,
    CONF_CURRENT_COMPRESSOR_WATER_INPUT_POWER,
    CONF_COMPRESSOR_ENERGY,
    CONF_ADD_ENERGY,
    CONF_HOT_WATER_ENERGY,
    CONF_COMPRESSOR_RUNTIME,
    CONF_TOTAL_RUNTIME,
    CONF_ROOM_HEATING_SETTING,
    CONF_HOT_WATER_SETTING,
    CONF_FAN_SPEED_DUTY,
    CONF_HOT_WATER_CALCULATED_SETTING,
    CONF_EXPANSION_VALVE_CALCULATED_SETTING,
    CONF_EXPANSION_VALVE_TEMPERATURE_DIFFERENCE,
    CONF_HEATING_COP,
    CONF_WATER_COP,
    CONF_TE3_INDOOR_TEMP_OFFSET,
    CONF_TARGET_FLOW_WATER_TEMPERATURE,
    UNIT_DAY
)

CODEOWNERS = ["@vinnyspb"]
DEPENDENCIES = ["comfortzone"]
# A difference in K must never be converted as an absolute temperature.
TEMPERATURE_DELTA = getattr(esp_const, "DEVICE_CLASS_TEMPERATURE_DELTA", cv.UNDEFINED)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_COMFORTZONE_ID): cv.use_id(ComfortzoneComponent),
        cv.Optional(CONF_FAN_TIME_TO_FILTER_CHANGE): sensor.sensor_schema(
            unit_of_measurement=UNIT_DAY,
            icon=ICON_FAN,
            device_class=DEVICE_CLASS_DURATION,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_TE0_OUTDOOR_TEMP): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_TE1_FLOW_WATER): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_TE2_RETURN_WATER): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_TE3_INDOOR_TEMP): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_TE4_HOT_GAS_TEMP): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_TE5_EXCHANGER_OUT): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_TE6_EVAPORATOR_IN): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_TE7_EXHAUST_AIR): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_TE24_HOT_WATER_TEMP): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_CURRENT_COMPRESSOR_FREQUENCY): sensor.sensor_schema(
            unit_of_measurement=UNIT_HERTZ,
            accuracy_decimals=1,
            icon=ICON_POWER,
            device_class=DEVICE_CLASS_FREQUENCY,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_CURRENT_COMPRESSOR_POWER): sensor.sensor_schema(
            unit_of_measurement=UNIT_WATT,
            icon=ICON_POWER,
            device_class=DEVICE_CLASS_POWER,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_CURRENT_COMPRESSOR_ADDITIONAL_POWER): sensor.sensor_schema(
            unit_of_measurement=UNIT_WATT,
            icon=ICON_POWER,
            device_class=DEVICE_CLASS_POWER,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_CURRENT_COMPRESSOR_TOTAL_POWER): sensor.sensor_schema(
            unit_of_measurement=UNIT_WATT,
            icon=ICON_POWER,
            device_class=DEVICE_CLASS_POWER,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_CURRENT_COMPRESSOR_INPUT_POWER): sensor.sensor_schema(
            unit_of_measurement=UNIT_WATT,
            icon=ICON_POWER,
            device_class=DEVICE_CLASS_POWER,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_CURRENT_COMPRESSOR_HEATING_INPUT_POWER): sensor.sensor_schema(
            unit_of_measurement=UNIT_WATT,
            icon=ICON_POWER,
            device_class=DEVICE_CLASS_POWER,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_CURRENT_COMPRESSOR_WATER_INPUT_POWER): sensor.sensor_schema(
            unit_of_measurement=UNIT_WATT,
            icon=ICON_POWER,
            device_class=DEVICE_CLASS_POWER,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_COMPRESSOR_ENERGY): sensor.sensor_schema(
            unit_of_measurement=UNIT_KILOWATT_HOURS,
            icon=ICON_POWER,
            device_class=DEVICE_CLASS_ENERGY,
            state_class=STATE_CLASS_TOTAL,
        ),
        cv.Optional(CONF_ADD_ENERGY): sensor.sensor_schema(
            unit_of_measurement=UNIT_KILOWATT_HOURS,
            icon=ICON_POWER,
            device_class=DEVICE_CLASS_ENERGY,
            state_class=STATE_CLASS_TOTAL,
        ),
        cv.Optional(CONF_HOT_WATER_ENERGY): sensor.sensor_schema(
            unit_of_measurement=UNIT_KILOWATT_HOURS,
            icon=ICON_POWER,
            device_class=DEVICE_CLASS_ENERGY,
            state_class=STATE_CLASS_TOTAL,
        ),
        cv.Optional(CONF_COMPRESSOR_RUNTIME): sensor.sensor_schema(
            unit_of_measurement=UNIT_MINUTE,
            icon=ICON_TIMER,
            device_class=DEVICE_CLASS_DURATION,
            state_class=STATE_CLASS_TOTAL,
        ),
        cv.Optional(CONF_TOTAL_RUNTIME): sensor.sensor_schema(
            unit_of_measurement=UNIT_MINUTE,
            icon=ICON_TIMER,
            device_class=DEVICE_CLASS_DURATION,
            state_class=STATE_CLASS_TOTAL,
        ),
        cv.Optional(CONF_ROOM_HEATING_SETTING): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_HOT_WATER_SETTING): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_FAN_SPEED_DUTY): sensor.sensor_schema(
            accuracy_decimals=1,
            unit_of_measurement=UNIT_PERCENT,
            icon=ICON_FAN,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_HOT_WATER_CALCULATED_SETTING): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_EXPANSION_VALVE_CALCULATED_SETTING): sensor.sensor_schema(
            unit_of_measurement=UNIT_KELVIN,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=TEMPERATURE_DELTA,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_EXPANSION_VALVE_TEMPERATURE_DIFFERENCE): sensor.sensor_schema(
            unit_of_measurement=UNIT_KELVIN,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=TEMPERATURE_DELTA,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_HEATING_COP): sensor.sensor_schema(
            icon=ICON_HEATING_COIL,
            accuracy_decimals=2,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_WATER_COP): sensor.sensor_schema(
            icon=ICON_HEATING_COIL,
            accuracy_decimals=2,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_TE3_INDOOR_TEMP_OFFSET): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_TARGET_FLOW_WATER_TEMPERATURE): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            icon=ICON_THERMOMETER,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
    }
)
DIAGNOSTICS_170 = {
    'flow_before_room_correction': ('°C', 1, 'temperature'),
    'flow_room_correction': ('K', 1, TEMPERATURE_DELTA),
    'hot_water_runtime_remaining': ('s', 0, 'duration'),
    'hot_water_pause_remaining': ('s', 0, 'duration'),
    'fireplace_remaining': ('s', 0, 'duration'),
    'condensing_temperature': ('°C', 1, 'temperature'),
    'condensing_pressure': ('bar', 1, 'pressure'),
    'evaporator_pressure': ('bar', 1, 'pressure'),
    'pressure_ratio': ('', 1, None),
    'heating_frequency_request': ('Hz', 1, 'frequency'),
    'hot_water_frequency_request': ('Hz', 1, 'frequency'),
    'compressor_frequency_request': ('Hz', 1, 'frequency'),
    'compressor_off_timer': ('s', 0, 'duration'),
    'compressor_start_timer': ('s', 0, 'duration'),
    'compressor_run_timer': ('s', 0, 'duration'),
    'cw_heater_allowed': ('K', 1, TEMPERATURE_DELTA),
    'circulation_pump_setting': ('%', 1, None),
    'defrost_threshold': ('°C', 1, 'temperature'),
    'defrost_remaining': ('s', 0, 'duration'),
    'defrost_heater_power': ('W', 0, 'power'),
    'circulation_command': ('%', 1, None),
    'hot_water_hysteresis': ('K', 1, TEMPERATURE_DELTA),
    'fan_low_adjustment': ('%', 1, None),
    'fan_boost_adjustment': ('%', 1, None),
    'heating_compressor_min_frequency': ('Hz', 1, 'frequency'),
    'heating_compressor_max_frequency': ('Hz', 1, 'frequency'),
}
EXTRA_SENSORS = {
    **DIAGNOSTICS_170,
    # Keep candidate counters out of long-term energy and measurement statistics.
    **{f'heater_stage_{stage}_starts': ('', 0, None) for stage in range(1, 5)},
    'sensors_te10_temp': ('°C', 1, 'temperature'),
    'heating_curve': ('', 0, None),
    'hot_water_max_runtime': ('min', 0, 'duration'),
    'hot_water_pause_time': ('min', 0, 'duration'),
    'hot_water_extra_setting': ('°C', 1, 'temperature'),
    'hot_water_extra_time': ('min', 0, 'duration'),
    'normal_fan_speed': ('%', 1, None),
    'hot_water_compressor_min_frequency': ('Hz', 1, 'frequency'),
    'hot_water_compressor_max_frequency': ('Hz', 1, 'frequency'),
    'pending_alarm_mask': ('', 0, None),
    'acknowledged_alarm_mask': ('', 0, None),
}
CONFIG_SCHEMA = CONFIG_SCHEMA.extend({
    cv.Optional(key): sensor.sensor_schema(**dict(
        unit_of_measurement=unit, accuracy_decimals=decimals,
        **({"state_class": STATE_CLASS_MEASUREMENT} if key in DIAGNOSTICS_170 else {}),
        **({"device_class": device_class} if device_class else {}),
    )) for key, (unit, decimals, device_class) in EXTRA_SENSORS.items()
})

SENSORS_INIT = {
    CONF_FAN_TIME_TO_FILTER_CHANGE: "set_fan_time_to_filter_change_sensor",
    CONF_TE0_OUTDOOR_TEMP: "set_te0_outdoor_temp_sensor",
    CONF_TE1_FLOW_WATER: "set_te1_flow_water_sensor",
    CONF_TE2_RETURN_WATER: "set_te2_return_water_sensor",
    CONF_TE3_INDOOR_TEMP: "set_te3_indoor_temp_sensor",
    CONF_TE4_HOT_GAS_TEMP: "set_te4_hot_gas_temp_sensor",
    CONF_TE5_EXCHANGER_OUT: "set_te5_exchanger_out_sensor",
    CONF_TE6_EVAPORATOR_IN: "set_te6_evaporator_in_sensor",
    CONF_TE7_EXHAUST_AIR: "set_te7_exhaust_air_sensor",
    CONF_TE24_HOT_WATER_TEMP: "set_te24_hot_water_temp_sensor",
    CONF_CURRENT_COMPRESSOR_FREQUENCY: "set_current_compressor_frequency_sensor",
    CONF_CURRENT_COMPRESSOR_POWER: "set_current_compressor_power_sensor",
    CONF_CURRENT_COMPRESSOR_ADDITIONAL_POWER: "set_current_add_power_sensor",
    CONF_CURRENT_COMPRESSOR_TOTAL_POWER: "set_current_total_power_sensor",
    CONF_CURRENT_COMPRESSOR_INPUT_POWER: "set_current_compressor_input_power_sensor",
    CONF_CURRENT_COMPRESSOR_HEATING_INPUT_POWER: "set_current_compressor_heating_input_power_sensor",
    CONF_CURRENT_COMPRESSOR_WATER_INPUT_POWER: "set_current_compressor_water_input_power_sensor",
    CONF_COMPRESSOR_ENERGY: "set_compressor_energy_sensor",
    CONF_ADD_ENERGY: "set_add_energy_sensor",
    CONF_HOT_WATER_ENERGY: "set_hot_water_energy_sensor",
    CONF_COMPRESSOR_RUNTIME: "set_compressor_runtime_sensor",
    CONF_TOTAL_RUNTIME: "set_total_runtime_sensor",
    CONF_ROOM_HEATING_SETTING: "set_room_heating_setting_sensor",
    CONF_HOT_WATER_SETTING: "set_hot_water_setting_sensor",
    CONF_FAN_SPEED_DUTY: "set_fan_speed_duty_sensor",
    CONF_HOT_WATER_CALCULATED_SETTING: "set_hot_water_calculated_setting_sensor",
    CONF_EXPANSION_VALVE_CALCULATED_SETTING: "set_expansion_valve_calculated_setting_sensor",
    CONF_EXPANSION_VALVE_TEMPERATURE_DIFFERENCE: "set_expansion_valve_temperature_difference_sensor",
    CONF_HEATING_COP: "set_heating_cop_sensor",
    CONF_WATER_COP: "set_water_cop_sensor",
    CONF_TE3_INDOOR_TEMP_OFFSET: "set_te3_indoor_temp_offset_sensor",
    CONF_TARGET_FLOW_WATER_TEMPERATURE: "set_target_flow_water_temperature_sensor",
}

SENSORS_INIT.update({key: "set_"+key+"_sensor" for key in EXTRA_SENSORS})

async def to_code(config):
    hub = await cg.get_variable(config[CONF_COMFORTZONE_ID])

    for key, funcName in SENSORS_INIT.items():
        if key in config:
            sens = await sensor.new_sensor(config[key])
            cg.add(getattr(hub, funcName)(sens))
