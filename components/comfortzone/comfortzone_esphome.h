#pragma once
#include "esphome/core/defines.h"
#include "comfortzone_energy.h"
#include "comfortzone_clock_sync.h"
#ifdef USE_TIME
#include "esphome/components/time/real_time_clock.h"
#endif

#include <cmath>
#include <vector>

#include "esphome/core/component.h"
#include "esphome/components/socket/socket.h"
#include "esphome/components/uart/uart.h"
#include "esphome/components/globals/globals_component.h"
#include "esphome/components/api/custom_api_device.h"

#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif

#ifdef USE_CLIMATE
#include "esphome/components/climate/climate.h"
#endif

#ifdef USE_SENSOR
#include "esphome/components/sensor/sensor.h"
#endif

#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif

#include "comfortzone_heatpump.h"
#include "comfortzone_controls.h"

namespace esphome::comfortzone
{
class ComfortzoneComponent;
class EspHomeRS485Interface;
#ifdef USE_CLIMATE
  class ComfortzoneHeatpumpClimate : public climate::Climate
  {
  public:
    void control(const climate::ClimateCall &call) override;
    climate::ClimateTraits traits() override;
    void set_parent(ComfortzoneComponent *parent);
  private:
    ComfortzoneComponent *parent_{nullptr};
  };

  class ComfortzoneWaterHeaterClimate : public climate::Climate
  {
  public:
    void control(const climate::ClimateCall &call) override;
    climate::ClimateTraits traits() override;
    void set_parent(ComfortzoneComponent *parent);
  private:
    ComfortzoneComponent *parent_{nullptr};
  };
#endif

  class ComfortzoneComponent :
#ifdef USE_API
      public api::CustomAPIDevice,
#endif
      public Component,
      public uart::UARTDevice
  {
  public:
    float get_setup_priority() const override;

    void set_te3_offset_global(globals::RestoringGlobalsComponent<float> *te3_offset);
    void set_re_de_pin(GPIOPin *re_de_pin);
    void set_rx_idle_pin(int pin) { rx_idle_pin_ = pin; }
    void set_tx_monitor_pin(int pin) { tx_monitor_pin_ = pin; }
    void set_controller_address(uint32_t address) { controller_address_ = address; }
    void set_zero_byte_idle(bool enabled) { zero_byte_idle_ = enabled; }
    void set_ex50_circuit_allocation(bool enabled) { ex50_circuit_allocation_ = enabled; }

#ifdef USE_SELECT
    void set_priority_select(ComfortzoneFanSelect *entity) { priority_select_ = entity; entity->set_parent(this); }
    void set_fan_select(ComfortzoneFanSelect *entity) { fan_select_ = entity; entity->set_parent(this); }
#endif
#ifdef USE_NUMBER
    void set_curve_number(ComfortzoneCurveNumber *entity) { curve_number_ = entity; entity->set_parent(this); }
#endif
#ifdef USE_SENSOR
    void set_sensors_te10_temp_sensor(sensor::Sensor *value) { sensors_te10_temp_ = value; }
    void set_heating_curve_sensor(sensor::Sensor *value) { heating_curve_ = value; }
    void set_hot_water_max_runtime_sensor(sensor::Sensor *value) { hot_water_max_runtime_ = value; }
    void set_hot_water_pause_time_sensor(sensor::Sensor *value) { hot_water_pause_time_ = value; }
    void set_hot_water_extra_setting_sensor(sensor::Sensor *value) { hot_water_extra_setting_ = value; }
    void set_hot_water_extra_time_sensor(sensor::Sensor *value) { hot_water_extra_time_ = value; }
    void set_normal_fan_speed_sensor(sensor::Sensor *value) { normal_fan_speed_ = value; }
    void set_hot_water_compressor_min_frequency_sensor(sensor::Sensor *value) { hot_water_compressor_min_frequency_ = value; }
    void set_hot_water_compressor_max_frequency_sensor(sensor::Sensor *value) { hot_water_compressor_max_frequency_ = value; }
    void set_pending_alarm_mask_sensor(sensor::Sensor *value) { pending_alarm_mask_ = value; }
    void set_acknowledged_alarm_mask_sensor(sensor::Sensor *value) { acknowledged_alarm_mask_ = value; }
    void set_flow_before_room_correction_sensor(sensor::Sensor *value) { flow_before_room_correction_ = value; }
    void set_flow_room_correction_sensor(sensor::Sensor *value) { flow_room_correction_ = value; }
    void set_hot_water_runtime_remaining_sensor(sensor::Sensor *value) { hot_water_runtime_remaining_ = value; }
    void set_hot_water_pause_remaining_sensor(sensor::Sensor *value) { hot_water_pause_remaining_ = value; }
    void set_condensing_temperature_sensor(sensor::Sensor *value) { condensing_temperature_ = value; }
    void set_condensing_pressure_sensor(sensor::Sensor *value) { condensing_pressure_ = value; }
    void set_evaporator_pressure_sensor(sensor::Sensor *value) { evaporator_pressure_ = value; }
    void set_pressure_ratio_sensor(sensor::Sensor *value) { pressure_ratio_ = value; }
    void set_heating_frequency_request_sensor(sensor::Sensor *value) { heating_frequency_request_ = value; }
    void set_hot_water_frequency_request_sensor(sensor::Sensor *value) { hot_water_frequency_request_ = value; }
    void set_compressor_frequency_request_sensor(sensor::Sensor *value) { compressor_frequency_request_ = value; }
    void set_compressor_off_timer_sensor(sensor::Sensor *value) { compressor_off_timer_ = value; }
    void set_compressor_start_timer_sensor(sensor::Sensor *value) { compressor_start_timer_ = value; }
    void set_compressor_run_timer_sensor(sensor::Sensor *value) { compressor_run_timer_ = value; }
    void set_fireplace_remaining_sensor(sensor::Sensor *value) { fireplace_remaining_ = value; }
    void set_heater_stage_1_starts_sensor(sensor::Sensor *value) { heater_stage_1_starts_ = value; }
    void set_heater_stage_2_starts_sensor(sensor::Sensor *value) { heater_stage_2_starts_ = value; }
    void set_heater_stage_3_starts_sensor(sensor::Sensor *value) { heater_stage_3_starts_ = value; }
    void set_heater_stage_4_starts_sensor(sensor::Sensor *value) { heater_stage_4_starts_ = value; }
    void set_cw_heater_allowed_sensor(sensor::Sensor *value) { cw_heater_allowed_ = value; }
    void set_circulation_pump_setting_sensor(sensor::Sensor *value) { circulation_pump_setting_ = value; }
    void set_circulation_command_sensor(sensor::Sensor *value) { circulation_command_ = value; }
    void set_defrost_heater_power_sensor(sensor::Sensor *value) { defrost_heater_power_ = value; }
    void set_defrost_remaining_sensor(sensor::Sensor *value) { defrost_remaining_ = value; }
    void set_defrost_threshold_sensor(sensor::Sensor *value) { defrost_threshold_ = value; }
    void set_hot_water_hysteresis_sensor(sensor::Sensor *value) { hot_water_hysteresis_ = value; }
    void set_fan_low_adjustment_sensor(sensor::Sensor *value) { fan_low_adjustment_ = value; }
    void set_fan_boost_adjustment_sensor(sensor::Sensor *value) { fan_boost_adjustment_ = value; }
    void set_heating_compressor_min_frequency_sensor(sensor::Sensor *value) { heating_compressor_min_frequency_ = value; }
    void set_heating_compressor_max_frequency_sensor(sensor::Sensor *value) { heating_compressor_max_frequency_ = value; }
    void set_fan_time_to_filter_change_sensor(sensor::Sensor *fan_time_to_filter_change);
    void set_te0_outdoor_temp_sensor(sensor::Sensor *sensors_te0_outdoor_temp);
    void set_te1_flow_water_sensor(sensor::Sensor *sensors_te1_flow_water);
    void set_te2_return_water_sensor(sensor::Sensor *sensors_te2_return_water);
    void set_te3_indoor_temp_sensor(sensor::Sensor *sensors_te3_indoor_temp);
    void set_te4_hot_gas_temp_sensor(sensor::Sensor *sensors_te4_hot_gas_temp);
    void set_te5_exchanger_out_sensor(sensor::Sensor *sensors_te5_exchanger_out);
    void set_te6_evaporator_in_sensor(sensor::Sensor *sensors_te6_evaporator_in);
    void set_te7_exhaust_air_sensor(sensor::Sensor *sensors_te7_exhaust_air);
    void set_te24_hot_water_temp_sensor(sensor::Sensor *sensors_te24_hot_water_temp);
    void set_current_compressor_frequency_sensor(sensor::Sensor *heatpump_current_compressor_frequency);
    void set_current_compressor_power_sensor(sensor::Sensor *heatpump_current_compressor_power);
    void set_current_add_power_sensor(sensor::Sensor *heatpump_current_add_power);
    void set_current_total_power_sensor(sensor::Sensor *heatpump_current_total_power);
    void set_current_compressor_input_power_sensor(sensor::Sensor *heatpump_current_compressor_input_power);
    void set_current_compressor_heating_input_power_sensor(sensor::Sensor *heatpump_current_compressor_heating_input_power);
    void set_current_compressor_water_input_power_sensor(sensor::Sensor *heatpump_current_compressor_water_input_power);
    void set_compressor_energy_sensor(sensor::Sensor *compressor_energy);
    void set_add_energy_sensor(sensor::Sensor *add_energy);
    void set_hot_water_energy_sensor(sensor::Sensor *hot_water_energy);
    void set_compressor_runtime_sensor(sensor::Sensor *compressor_runtime);
    void set_total_runtime_sensor(sensor::Sensor *total_runtime);
    void set_hot_water_setting_sensor(sensor::Sensor *hot_water_setting);
    void set_room_heating_setting_sensor(sensor::Sensor *room_heating_setting);
    void set_fan_speed_duty_sensor(sensor::Sensor *fan_speed_duty);
    void set_hot_water_calculated_setting_sensor(sensor::Sensor *hot_water_calculated_setting);
    void set_expansion_valve_calculated_setting_sensor(sensor::Sensor *expansion_valve_calculated_setting);
    void set_expansion_valve_temperature_difference_sensor(sensor::Sensor *expansion_valve_temperature_difference);
    void set_heating_cop_sensor(sensor::Sensor *heating_cop);
    void set_water_cop_sensor(sensor::Sensor *water_cop);
    void set_te3_indoor_temp_offset_sensor(sensor::Sensor *sensors_te3_indoor_temp_offset);
    void set_target_flow_water_temperature_sensor(sensor::Sensor *target_flow_water_temperature);
#endif

#ifdef USE_BINARY_SENSOR
    void set_filter_alarm_sensor(binary_sensor::BinarySensor *filter_alarm);
    void set_hot_water_production_sensor(binary_sensor::BinarySensor *hot_water_production);
    void set_room_heating_in_progress_sensor(binary_sensor::BinarySensor *room_heating_in_progress);
    void set_additional_power_enabled_sensor(binary_sensor::BinarySensor *additional_power_enabled);
    void set_defrost_enabled_sensor(binary_sensor::BinarySensor *defrost_enabled);
    void set_fireplace_mode_sensor(binary_sensor::BinarySensor *sensor) { fireplace_mode_ = sensor; }
    void set_suspected_alarm_stop_sensor(binary_sensor::BinarySensor *value) { suspected_alarm_stop_ = value; }
    void set_electric_heater_only_sensor(binary_sensor::BinarySensor *value) { electric_heater_only_ = value; }
    void set_alarm_log_fresh_sensor(binary_sensor::BinarySensor *value) { alarm_log_fresh_ = value; }
    void set_heating_demand_sensor(binary_sensor::BinarySensor *value) { heating_demand_ = value; }
    void set_water_demand_sensor(binary_sensor::BinarySensor *value) { water_demand_ = value; }
    void set_water_compressor_request_sensor(binary_sensor::BinarySensor *value) { water_compressor_request_ = value; }
    void set_water_output_sensor(binary_sensor::BinarySensor *value) { water_output_ = value; }
    void set_compressor_output_sensor(binary_sensor::BinarySensor *value) { compressor_output_ = value; }
    void set_cold_weather_sensor(binary_sensor::BinarySensor *value) { cold_weather_ = value; }
    void set_day_period_sensor(binary_sensor::BinarySensor *value) { day_period_ = value; }
    void set_scheduled_start_sensor(binary_sensor::BinarySensor *value) { scheduled_start_ = value; }
    void set_extra_hot_water_setting_sensor(binary_sensor::BinarySensor *extra_hot_water_setting);
#endif

#ifdef USE_TEXT_SENSOR
    void set_raw_status_sensor(text_sensor::TextSensor *value) { raw_status_ = value; }
    void set_last_alarm_sensor(text_sensor::TextSensor *value) { last_alarm_ = value; }
    void set_last_alarm_code_sensor(text_sensor::TextSensor *value) { last_alarm_code_ = value; }
    void set_last_alarm_time_sensor(text_sensor::TextSensor *value) { last_alarm_time_ = value; }
    void set_last_pump_event_sensor(text_sensor::TextSensor *value) { last_pump_event_ = value; }
    void set_heater_stages_sensor(text_sensor::TextSensor *value) { heater_stages_ = value; }
    void set_heater_destination_sensor(text_sensor::TextSensor *value) { heater_destination_ = value; }
    void set_defrost_phase_sensor(text_sensor::TextSensor *value) { defrost_phase_ = value; }
    void set_compressor_allocation_sensor(text_sensor::TextSensor *value) { compressor_allocation_ = value; }
    void set_pump_datetime_sensor(text_sensor::TextSensor *value) { pump_datetime_ = value; }
    void set_last_write_result_sensor(text_sensor::TextSensor *value) { last_write_result_ = value; }
    void set_compressor_activity_sensor(text_sensor::TextSensor *compressor_activity);
    void set_mode_sensor(text_sensor::TextSensor *mode);
    void set_fan_speed_sensor(text_sensor::TextSensor *fan_speed);
    void set_hot_water_priority_setting_sensor(text_sensor::TextSensor *hot_water_priority_setting);
#endif

#ifdef USE_CLIMATE
    void set_heatpump_climate(ComfortzoneHeatpumpClimate *heatpump_climate);
    void set_water_heater_climate(ComfortzoneWaterHeaterClimate *water_heater_climate);
#endif
    comfortzone_heatpump *get_heatpump() const;
    void start_clock_sync();
#ifdef USE_TIME
    void set_time_source(time::RealTimeClock *source) { time_source_ = source; }
#endif
    bool request_write(comfortzone_heatpump::WriteKind kind, float value, uint16_t sensor = 0);

    void dump_config() override;

#ifdef USE_API
    void debug_reroute(std::string ip, float port, float timeout);
    void debug_uart(std::string ip, float port, float timeout, float rx_pin);
    void debug_direction();
    void debug_read_probe(float requested_mode);
    void debug_tx_pad();
#if HP_PROTOCOL == HP_PROTOCOL_2_50
    void set_holiday_days(int32_t days);
    void set_heating_curve(float curve);
#endif
    void set_sensor_offset(float sensor_num, float temp_offset); // sensor: [0:7], offset in °C (-10.0° -> 10.0°)
    void override_indoor_temperature(float temp);
    void enable_fireplace_mode();
    void disable_fireplace_mode();
#endif

    void setup() override;
    void loop() override;
    void on_shutdown() override;

  private:
#ifdef USE_SELECT
    ComfortzoneFanSelect *fan_select_{nullptr};
    ComfortzoneFanSelect *priority_select_{nullptr};
#endif
#ifdef USE_NUMBER
    ComfortzoneCurveNumber *curve_number_{nullptr};
#endif
    void finish_write();
    void poll_clock_sync_();
    void report_clock_sync_(const char *message);
    ClockSync clock_sync_;
    bool issuing_clock_write_{false};
#ifdef USE_TIME
    time::RealTimeClock *time_source_{nullptr};
#endif
#if HP_PROTOCOL == HP_PROTOCOL_1_7
    void publish_operating_170_();
    uint32_t last_operating_update_{0};
#endif
    EspHomeRS485Interface *rs485_adapter_{nullptr};
    int rx_idle_pin_{-1};
    int tx_monitor_pin_{-1};
    uint8_t probe_phase_{0}; // 0=idle, 1=waiting, 2=DE preamble, 3=receiving
    int probe_mode_{0};
    uint32_t probe_started_{0};
    uint32_t probe_phase_started_{0};
    void poll_read_probe_();
    uint32_t controller_address_{0x45726963};
    bool zero_byte_idle_{false};
    bool ex50_circuit_allocation_{false};
    bool raw_uart_debug_{false};
    bool direction_active_{false};
    bool direction_settled_{false};
    uint32_t direction_started_{0};
    uint32_t direction_rx_start_{0};
    uint32_t direction_low_samples_{0};
    uint32_t direction_high_samples_{0};
    void disable_debugging();
    void forward_to_udp();
    void set_fireplace_mode(bool enable);

    globals::RestoringGlobalsComponent<float> *te3_offset_{nullptr};

    GPIOPin *re_de_pin_{nullptr};

#ifdef USE_SENSOR
    sensor::Sensor *sensors_te10_temp_{nullptr};
    sensor::Sensor *heating_curve_{nullptr};
    sensor::Sensor *hot_water_max_runtime_{nullptr};
    sensor::Sensor *hot_water_pause_time_{nullptr};
    sensor::Sensor *hot_water_extra_setting_{nullptr};
    sensor::Sensor *hot_water_extra_time_{nullptr};
    sensor::Sensor *normal_fan_speed_{nullptr};
    sensor::Sensor *hot_water_compressor_min_frequency_{nullptr};
    sensor::Sensor *hot_water_compressor_max_frequency_{nullptr};
    sensor::Sensor *pending_alarm_mask_{nullptr};
    sensor::Sensor *acknowledged_alarm_mask_{nullptr};
    sensor::Sensor *flow_before_room_correction_{nullptr};
    sensor::Sensor *flow_room_correction_{nullptr};
    sensor::Sensor *hot_water_runtime_remaining_{nullptr};
    sensor::Sensor *hot_water_pause_remaining_{nullptr};
    sensor::Sensor *condensing_temperature_{nullptr};
    sensor::Sensor *condensing_pressure_{nullptr};
    sensor::Sensor *evaporator_pressure_{nullptr};
    sensor::Sensor *pressure_ratio_{nullptr};
    sensor::Sensor *heating_frequency_request_{nullptr};
    sensor::Sensor *hot_water_frequency_request_{nullptr};
    sensor::Sensor *compressor_frequency_request_{nullptr};
    sensor::Sensor *compressor_off_timer_{nullptr};
    sensor::Sensor *compressor_start_timer_{nullptr};
    sensor::Sensor *compressor_run_timer_{nullptr};
    sensor::Sensor *fireplace_remaining_{nullptr};
    sensor::Sensor *heater_stage_1_starts_{nullptr};
    sensor::Sensor *heater_stage_2_starts_{nullptr};
    sensor::Sensor *heater_stage_3_starts_{nullptr};
    sensor::Sensor *heater_stage_4_starts_{nullptr};
    sensor::Sensor *cw_heater_allowed_{nullptr};
    sensor::Sensor *circulation_pump_setting_{nullptr};
    sensor::Sensor *circulation_command_{nullptr};
    sensor::Sensor *defrost_heater_power_{nullptr};
    sensor::Sensor *defrost_remaining_{nullptr};
    sensor::Sensor *defrost_threshold_{nullptr};
    sensor::Sensor *hot_water_hysteresis_{nullptr};
    sensor::Sensor *fan_low_adjustment_{nullptr};
    sensor::Sensor *fan_boost_adjustment_{nullptr};
    sensor::Sensor *heating_compressor_min_frequency_{nullptr};
    sensor::Sensor *heating_compressor_max_frequency_{nullptr};
    sensor::Sensor *fan_time_to_filter_change_{nullptr};   // days (proto: 1.60, 1.80)
    sensor::Sensor *sensors_te0_outdoor_temp_{nullptr};    // °C, * 10 (proto: 1.60, 1.80)
    sensor::Sensor *sensors_te1_flow_water_{nullptr};      // °C, * 10 (proto: 1.60, 1.80)
    sensor::Sensor *sensors_te2_return_water_{nullptr};    // °C, * 10 (proto: 1.60, 1.80)
    sensor::Sensor *sensors_te3_indoor_temp_{nullptr};     // °C, * 10 (proto: 1.60, 1.80)
    sensor::Sensor *sensors_te4_hot_gas_temp_{nullptr};    // °C, * 10 (proto: 1.60, 1.80)
    sensor::Sensor *sensors_te5_exchanger_out_{nullptr};   // °C, * 10 (proto: 1.60, 1.80)
    sensor::Sensor *sensors_te6_evaporator_in_{nullptr};   // °C, * 10 (proto: 1.60, 1.80)
    sensor::Sensor *sensors_te7_exhaust_air_{nullptr};     // °C, * 10 (proto: 1.60, 1.80)
    sensor::Sensor *sensors_te24_hot_water_temp_{nullptr}; // °C, * 10 (proto: 1.60, 1.80)

    sensor::Sensor *heatpump_current_compressor_frequency_{nullptr}; // Hz, * 10 (proto: 1.60, 1.80)

    sensor::Sensor *heatpump_current_compressor_power_{nullptr};               // W = power generated by compressor (proto: 1.60, 1.80)
    sensor::Sensor *heatpump_current_add_power_{nullptr};                      // W = additional power (resistor) (proto: 1.60, 1.80)
    sensor::Sensor *heatpump_current_total_power_{nullptr};                    // W = total power produced (proto: 1.60, 1.80)
    sensor::Sensor *heatpump_current_compressor_input_power_{nullptr};         // W = power sent to compressor (proto: 1.60, 1.80)
    sensor::Sensor *heatpump_current_compressor_heating_input_power_{nullptr}; // W = power sent to compressor (proto: 1.60, 1.80)
    sensor::Sensor *heatpump_current_compressor_water_input_power_{nullptr};   // W = power sent to compressor (proto: 1.60, 1.80)

    sensor::Sensor *compressor_energy_{nullptr}; // kWh, * 100 (proto: 1.60, 1.80)
    sensor::Sensor *add_energy_{nullptr};        // kWh, * 100 (proto: 1.60, 1.80)
    sensor::Sensor *hot_water_energy_{nullptr};  // kWh, * 100 (proto: 1.60, 1.80)

    sensor::Sensor *compressor_runtime_{nullptr}; // minutes (proto: 1.60, 1.80)
    sensor::Sensor *total_runtime_{nullptr};      // minutes (proto: 1.60, 1.80)

    sensor::Sensor *room_heating_setting_{nullptr}; // °C, * 10 (user selected) (proto: 1.60, 1.80)
    sensor::Sensor *hot_water_setting_{nullptr};    // °C, * 10 (user selected) (proto: 1.60, 1.80)

    // current heatpump calculated setting
    sensor::Sensor *fan_speed_duty_{nullptr};               // %, * 10 (proto: 1.60, 1.80)
    sensor::Sensor *hot_water_calculated_setting_{nullptr}; // °C, * 10 (heatpump selected). can be hot_water_setting (no extra hot water) or a different value (proto: 1.60, 1.80)

    sensor::Sensor *expansion_valve_calculated_setting_{nullptr};     // K, * 10 (proto: 1.60, 1.80)
    sensor::Sensor *expansion_valve_temperature_difference_{nullptr}; // K, * 10 (proto: 1.60, 1.80)

    sensor::Sensor *heating_cop_{nullptr};
    sensor::Sensor *water_cop_{nullptr};

    sensor::Sensor *sensors_te3_indoor_temp_offset_{nullptr};

    sensor::Sensor *target_flow_water_temperature_{nullptr};
#endif

#ifdef USE_BINARY_SENSOR
    binary_sensor::BinarySensor *filter_alarm_{nullptr}; // true = replace/clean filter alarm, false = filter ok (proto: 1.60, 1.80)

    binary_sensor::BinarySensor *hot_water_production_{nullptr};     // true = on, false = off
    binary_sensor::BinarySensor *room_heating_in_progress_{nullptr}; // true = on, false = off

    binary_sensor::BinarySensor *additional_power_enabled_{nullptr}; // true = resistor is enabled, false = resistor is disabled (proto: 1.60, 1.80)

    binary_sensor::BinarySensor *defrost_enabled_{nullptr};
    binary_sensor::BinarySensor *suspected_alarm_stop_{nullptr};
    binary_sensor::BinarySensor *electric_heater_only_{nullptr};
    binary_sensor::BinarySensor *alarm_log_fresh_{nullptr};
    binary_sensor::BinarySensor *heating_demand_{nullptr};
    binary_sensor::BinarySensor *water_demand_{nullptr};
    binary_sensor::BinarySensor *water_compressor_request_{nullptr};
    binary_sensor::BinarySensor *water_output_{nullptr};
    binary_sensor::BinarySensor *compressor_output_{nullptr};
    binary_sensor::BinarySensor *cold_weather_{nullptr};
    binary_sensor::BinarySensor *day_period_{nullptr};
    binary_sensor::BinarySensor *scheduled_start_{nullptr};
    binary_sensor::BinarySensor *fireplace_mode_{nullptr};
    binary_sensor::BinarySensor *extra_hot_water_setting_{nullptr}; // true = on, false = off
#endif

#ifdef USE_TEXT_SENSOR
    text_sensor::TextSensor *raw_status_{nullptr};
    text_sensor::TextSensor *last_alarm_{nullptr};
    text_sensor::TextSensor *last_alarm_code_{nullptr};
    text_sensor::TextSensor *last_alarm_time_{nullptr};
    text_sensor::TextSensor *last_pump_event_{nullptr};
    text_sensor::TextSensor *heater_stages_{nullptr};
    text_sensor::TextSensor *heater_destination_{nullptr};
    text_sensor::TextSensor *defrost_phase_{nullptr};
    text_sensor::TextSensor *compressor_allocation_{nullptr};
    text_sensor::TextSensor *pump_datetime_{nullptr};
    text_sensor::TextSensor *last_write_result_{nullptr};
    int last_clock_second_{-1};
    text_sensor::TextSensor *compressor_activity_{nullptr}; // (proto: 1.60, 1.80)
    text_sensor::TextSensor *mode_{nullptr};                // (proto: 1.60, 1.80)

    // current user settings
    text_sensor::TextSensor *fan_speed_{nullptr}; // 1 = low, 2 = normal, 3 = fast

    text_sensor::TextSensor *hot_water_priority_setting_{nullptr}; // 1 = low, 2 = normal, 3 = fast
#endif

#ifdef USE_CLIMATE
    ComfortzoneHeatpumpClimate *heatpump_climate_{nullptr};
    ComfortzoneWaterHeaterClimate *water_heater_climate_{nullptr};
#endif

    // for debugging purposes
    uint8_t *grab_buffer_ = new uint8_t[256];
    uint16_t grab_frame_size_ = 0;
    uint32_t debug_started_ms_{0};
    uint32_t debug_duration_ms_{0};
    uint32_t last_trace_flush_{0};
    struct sockaddr_in src_addr_;
    struct sockaddr_in dest_addr_;
    std::unique_ptr<socket::Socket> sock_ = nullptr;

    comfortzone_heatpump *heatpump_{nullptr};
    bool pending_write_{false};
    bool pending_te3_offset_{false};
    bool pending_offset_override_{false};
    comfortzone_heatpump::WriteKind pending_write_kind_{comfortzone_heatpump::WriteKind::ROOM_TEMPERATURE};
    float pending_write_value_{0};
    uint32_t received_frames_{0};
    uint32_t corrupted_frames_{0};
    uint32_t unknown_frames_{0};
    uint32_t last_bus_report_{0};

    uint32_t last_indoor_temperature_override_{0};
    bool has_indoor_override_{false};
  };
}
