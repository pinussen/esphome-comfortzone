# Protocol 170 read registers

Generated from `registers_v170.json`; do not edit this table manually.

These are read mappings, not write authorization. `inherited` means the existing
library interpretation still needs independent confirmation. Firmware keeps raw
integer units and sentinels; presentation divides by the stated divisor.

| Bank:address | Field | Type | Divisor | Unit | Raw bounds | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| 00:02a5 | heating_curve | u8 | 1 |  | [1, 10] | capture |
| 00:02a6 | room_heating_setting | u16 | 10 | °C | [100, 500] | panel |
| 00:0330 | cw_heater_allowed | i16 | 10 | K | [-200, 50] | capture |
| 00:033a | circulation_pump_setting | i16 | 10 | % | [0, 1000] | inherited |
| 00:0373 | hot_water_setting | u16 | 10 | °C | [0, 1000] | panel |
| 00:0375 | hot_water_hysteresis | i16 | 10 | K | [0, 300] | capture |
| 00:03fa | fan_speed | u8 | 1 |  | [1, 3] | capture |
| 00:03d2 | hot_water_max_runtime | u8 | 1 | min | type range | inherited |
| 00:03d3 | hot_water_pause_time | u8 | 1 | min | type range | inherited |
| 00:03e4 | hot_water_compressor_min_frequency | u16 | 10 | Hz | type range | inherited |
| 00:03e6 | hot_water_compressor_max_frequency | u16 | 10 | Hz | type range | inherited |
| 00:03ec | hot_water_extra_setting | i16 | 10 | °C | type range | inherited |
| 00:03ee | hot_water_extra_time | u16 | 1 | min | type range | inherited |
| 00:03fb | normal_fan_speed | u16 | 10 | % | type range | inherited |
| 00:03fd | fan_low_adjustment | i16 | 10 | % | [-1000, 0] | capture |
| 00:03ff | fan_boost_adjustment | i16 | 10 | % | [0, 1000] | inherited |
| 00:0419 | fan_time_to_filter_change | u16 | 1 | days | type range | inherited |
| 00:0421 | heating_compressor_min_frequency | i16 | 10 | Hz | [0, 2000] | capture |
| 00:0423 | heating_compressor_max_frequency | i16 | 10 | Hz | [0, 2000] | capture |
| 01:0032 | sensors_te0_outdoor_temp | i16 | 10 | °C | type range | inherited |
| 01:0034 | sensors_te1_flow_water | i16 | 10 | °C | type range | inherited |
| 01:0036 | sensors_te2_return_water | i16 | 10 | °C | type range | inherited |
| 01:0038 | sensors_te3_indoor_temp | i16 | 10 | °C | type range | inherited |
| 01:003a | sensors_te4_hot_gas_temp | i16 | 10 | °C | type range | inherited |
| 01:003c | sensors_te5_exchanger_out | i16 | 10 | °C | type range | inherited |
| 01:003e | sensors_te6_evaporator_in | i16 | 10 | °C | type range | inherited |
| 01:0040 | sensors_te7_exhaust_air | i16 | 10 | °C | type range | inherited |
| 01:0046 | sensors_te10_temp | i16 | 10 | °C | type range | inherited |
| 01:0062 | sensors_te24_hot_water_temp | i16 | 10 | °C | type range | inherited |
| 01:001f | pending_alarm_mask | u16 | 1 |  | type range | inherited |
| 01:0027 | acknowledged_alarm_mask | u16 | 1 |  | type range | inherited |
| 01:01f3 | calculated_flow_set | i16 | 10 | °C | [-500, 1200] | capture |
| 01:01f9 | flow_room_correction | i16 | 10 | K | [-500, 500] | capture |
| 01:02b4 | hot_water_calculated_setting | i16 | 10 | °C | [0, 1000] | capture |
| 01:02b8 | hot_water_runtime_remaining | i16 | 1 | s | [0, 15300] | capture |
| 01:02ba | hot_water_pause_remaining | i16 | 1 | s | [0, 15300] | capture |
| 01:02c3 | fan_speed_duty | u16 | 10 | % | [0, 1000] | capture |
| 01:02c7 | fireplace_remaining | i16 | 1 | s | [0, 32767] | capture |
| 01:02cb | condensing_temperature | i16 | 10 | °C | [-500, 1500] | capture |
| 01:02cd | condensing_pressure | i16 | 10 | bar | [1, 1000] | capture |
| 01:02cf | evaporator_pressure | i16 | 10 | bar | [1, 1000] | capture |
| 01:02d1 | pressure_ratio | i16 | 10 |  | [1, 1000] | capture |
| 01:02d5 | heating_frequency_request | i16 | 10 | Hz | [0, 2000] | capture |
| 01:02d7 | hot_water_frequency_request | i16 | 10 | Hz | [0, 2000] | capture |
| 01:02d9 | compressor_frequency_request | i16 | 10 | Hz | [0, 2000] | capture |
| 01:02e9 | heatpump_current_compressor_frequency | u16 | 10 | Hz | type range | panel |
| 01:0313 | heatpump_current_compressor_power | u16 | 1 | W | type range | panel |
| 01:0315 | heatpump_current_add_power | u16 | 1 | W | type range | capture |
| 01:0319 | heatpump_current_total_power | u16 | 1 | W | type range | inherited |
| 01:0321 | heatpump_current_compressor_input_power | u16 | 1 | W | type range | inherited |
| 01:0323 | compressor_off_timer | i16 | 1 | s | [0, 3600] | capture |
| 01:0327 | compressor_start_timer | i16 | 1 | s | [0, 3600] | capture |
| 01:032f | compressor_run_timer | i16 | 1 | s | [0, 3600] | capture |
| 01:033d | expansion_valve_calculated_setting | i16 | 10 | K | [0, 800] | capture |
| 01:0341 | expansion_valve_temperature_difference | i16 | 10 | K | [-900, 1200] | capture |
| 05:0010 | heater_stage_1_starts | u32 | 1 | count | [0, 4294967294] | capture |
| 05:0014 | heater_stage_2_starts | u32 | 1 | count | [0, 4294967294] | capture |
| 05:0018 | heater_stage_3_starts | u32 | 1 | count | [0, 4294967294] | capture |
| 05:001c | heater_stage_4_starts | u32 | 1 | count | [0, 4294967294] | capture |
| 05:002c | compressor_energy | u32 | 100 | kWh | type range | inherited |
| 05:0030 | add_energy | u32 | 100 | kWh | type range | inherited |
| 05:0034 | hot_water_energy | u32 | 100 | kWh | type range | inherited |
| 05:0038 | compressor_runtime | u32 | 1 | min | type range | inherited |
| 05:003c | total_runtime | u32 | 1 | min | type range | inherited |

Each scalar must fit in one reply. The clock, derived values and bank 03
event journal have separate decoders. See the schema for evidence notes
and sentinel values.
