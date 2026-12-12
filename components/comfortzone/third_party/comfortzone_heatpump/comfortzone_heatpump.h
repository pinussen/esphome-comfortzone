/*
   This file is part of comfortzone_heatpump library.

   comfortzone_heatpump library is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   comfortzone_heatpump library is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with comfortzone_heatpump library.  If not, see <http://www.gnu.org/licenses/>.

   Copyright (C) 2017 Eric PREVOTEAU

   Original Author: Eric PREVOTEAU <digital.or@gmail.com>
*/

#ifndef _COMFORTZONE_HEATPUMP_H
#define _COMFORTZONE_HEATPUMP_H

#include <FastCRC.h>

#include <comfortzone_config.h>
#include <comfortzone_status.h>
#include <comfortzone_operating_v170.h>
#if HP_PROTOCOL == HP_PROTOCOL_1_7
#include <comfortzone_events_v170.h>
#endif
#include <platform_specific.h>
#include <rs485_interface.h>

class comfortzone_heatpump
{
	public:
	typedef enum processed_frame_type
	{
		PFT_NONE,		// no full frame received and process
		PFT_CORRUPTED,	// received frame was corrupted (CRC error)
		PFT_QUERY,		// received frame was a command
		PFT_REPLY,		// received frame was a reply
		PFT_UNKNOWN,	// received frame has an unknown type
	} PROCESSED_FRAME_TYPE;

	comfortzone_heatpump(RS485Interface* rs485) : rs485(rs485) {}

	void begin();

	// Non-blocking writes: accepted is not acknowledged. Call process() and
	// poll_write() from the main loop, then inspect write_result().
	enum class WriteKind { ROOM_TEMPERATURE, HOT_WATER_TEMPERATURE, SENSOR_OFFSET, FIREPLACE, FAN_SPEED, EXTRA_HOT_WATER, HEATING_CURVE, HOUR, MINUTE, HOT_WATER_PRIORITY, HOLIDAY_DAYS };
	enum class WriteResult { IDLE, WAITING_FOR_BUS, WAITING_FOR_REPLY, SUCCESS, FAILED };
	bool begin_write(WriteKind kind, float value, uint16_t sensor = 0);
	void poll_write();
	WriteResult write_result() const { return write_result_; }
	bool write_transmitted() const { return write_transmitted_; }
	bool write_busy() const {
		return write_result_ == WriteResult::WAITING_FOR_BUS || write_result_ == WriteResult::WAITING_FOR_REPLY;
	}

	// Function to call periodically to manage rs485 serial input
	PROCESSED_FRAME_TYPE process();

	// Counts complete received frames, not unique registers or decoded bytes.
	// The parser currently recognizes only R/r/W/w command headers.
	struct TrafficStats {
		uint32_t frames{}, crc_errors{}, read_requests{}, write_requests{};
		uint32_t read_replies{}, write_replies{}, decoded_read_replies{}, unhandled_read_replies{};
	};
	const TrafficStats &traffic_stats() const { return traffic_stats_; }
	
	// for debug purpose, it can be useful to get full frame
	// input: pointer on buffer where last full frame will be copied
	//        max size of buffer
	//        size of the last full frame received
	// If buffer is set to NULL, frame grabber is disabled
	// If buffer is not NULL, each time comfortzone_receive() reply is not PFT_NONE, the received frame will
	// be copied into buffer and *frame_size will be updated
	// recommended buffer_size is 256 bytes
	void set_grab_buffer(byte *buffer, uint16_t buffer_size, uint16_t *frame_size);

	// Functions to modify heatpump settings
	// timeout (in second) is the maximum duration before giving up (RS485 bus always busy)
	// output: true = ok, false = failed to process

	bool set_fan_speed(uint8_t fan_speed, int timeout = 5);					// 1 = low, 2 = normal, 3 = fast
	bool set_room_temperature(float room_temp, int timeout = 5);			// temperature in °C (10.0° -> 50.0°, step 0.1°)
	bool set_hot_water_temperature(float room_temp, int timeout = 5);	// temperature in °C (10.0° -> 60.0°, step 0.1°)
	bool set_led_luminosity(uint8_t led_level, int timeout = 5);			// 0 = off -> 6 = highest level

	bool set_hour(uint8_t hour, int timeout = 5);			// 0-23
	bool set_minute(uint8_t minute, int timeout = 5);			// 0-59

	bool set_day(uint8_t day, int timeout = 5);			// 1-31
	bool set_month(uint8_t month, int timeout = 5);			// 1-12
	bool set_year(uint16_t year, int timeout = 5);			// 2000-2255

	bool set_extra_hot_water(bool enable, int timeout = 5);	// true = enable, false = disable
	bool set_automatic_daylight_saving(bool enable, int timeout = 5);	// true = enable, false = disable

	bool set_fireplace_mode(bool enable, int timeout = 5); // true = enable, false = disable
	bool set_fan_boost(bool enable, int timeout = 5);	// true = temporary fan high speed, false = back to normal (protocol 2.50 only)
	bool set_cooling_mode(bool enable, int timeout = 5);	// true = cooling mode on, false = off (protocol 2.50 only)
	bool set_hot_water_priority(uint8_t priority, int timeout = 5);	// 1 = low, 2 = normal, 3 = high (protocol 2.50 only)
	bool acknowledge_alarm(uint16_t alarm_mask, int timeout = 5);	// alarm bits to acknowledge, e.g. CZ_ALARM_FILTER or comfortzone_status.alarm_pending_mask (protocol 2.50 only)
	bool set_filter_days_left(uint16_t days, int timeout = 5);		// filter change countdown in days; writing the interval resets the filter alarm (protocol 2.50 only)
	bool set_holiday_days(uint16_t days, int timeout = 5);			// holiday reduction in days, 0 = off (protocol 2.50 only)
	bool set_filter_interval(uint16_t days, int timeout = 5);			// filter change interval in days (protocol 2.50 only)
	bool set_heating_curve(float curve, int timeout = 5);				// heating curve: 170 integer 1..10; 250 0.0..25.5 in steps of 0.1

	// Wire representation of a validated sensor calibration (-10..10 °C).
	static int8_t sensor_offset_tenths(float offset) { return static_cast<int8_t>(offset * 10.0); }
	bool set_sensor_offset(uint16_t sensor_num, float temp_offset, int timeout = 5);	// sensor: [0:7], offset in °C (-10.0° -> 10.0°)

	// when debug mode is enabled, functions may return messages
	char last_message[COMFORTZONE_HEATPUMP_LAST_MESSAGE_BUFFER_SIZE] = {0};

	void enable_debug_mode(bool debug_flag);		// true = debug mode on, false = debug mode off

	// modify default address of heatpump
	void set_heatpump_addr(byte new_heatpump_addr[4]);
	void set_controller_addr(const byte address[4]);
	// Explicit site-specific assumption: zero-only traffic after a valid pump
	// reply is idle filler. Isolated 0x40 framing artifacts restart the quiet
	// timer; other nonzero bytes revoke permission until the next valid reply.
	void set_zero_byte_idle(bool enabled) { zero_byte_idle_ = enabled; }

	// milliseconds since the last valid frame was received, or ULONG_MAX when no frame has been received yet
	// (bus health; the control panel polls every ~3 s)
	unsigned long last_frame_age() { return frame_received ? (millis() - last_valid_frame_timestamp_) : (unsigned long)-1; }

	// try to guess heatpump address (if needed, must be called after begin)
	bool guess_heatpump_addr(byte guessed_addr[4], int timeout = 5);

	// current status
	COMFORTZONE_STATUS comfortzone_status;

#if HP_PROTOCOL == HP_PROTOCOL_1_7
    bool priority_fresh() const { return comfortzone_status.hot_water_priority_setting.has_value() && static_cast<uint32_t>(millis()-priority_read_time_) <= ComfortzoneOperating170::MAX_AGE_MS; }
    bool fireplace_fresh() const { return comfortzone_status.fireplace_mode_enabled.has_value() && static_cast<uint32_t>(millis()-fireplace_read_time_) <= ComfortzoneOperating170::MAX_AGE_MS; }
    bool extra_water_fresh() const { return comfortzone_status.extra_hot_water_setting.has_value() && static_cast<uint32_t>(millis()-extra_water_read_time_) <= ComfortzoneOperating170::MAX_AGE_MS; }
	uint32_t clock_read_sequence() const { return clock_read_sequence_; }
	uint32_t clock_read_time() const { return clock_read_time_; }
	// Ages must use the decoder's timer, not a caller's different tick epoch.
	uint32_t clock_read_age() const;
	const ComfortzoneEvents170 &events_170() const { return events_170_; }
	bool events_fresh() const { return events_170_.fresh(static_cast<uint32_t>(millis())); }
	void set_ex50_circuit_allocation(bool enabled) { ex50_circuit_allocation_ = enabled; }
	ComfortzoneOperating170::Result operating_170() const;
	ComfortzoneOperating170::Result operating_170(uint32_t now) const;
#endif

	private:
	friend class czdec;
	friend class czcraft;

#if HP_PROTOCOL == HP_PROTOCOL_1_7
	ComfortzoneEvents170 events_170_;
	ComfortzoneOperating170 operating_170_;
	bool ex50_circuit_allocation_{false};
    uint32_t priority_read_time_{0}, fireplace_read_time_{0}, extra_water_read_time_{0};
    bool stage_priority_170_(bool set_bits);
    bool priority_set_phase_{false};
	uint32_t clock_read_sequence_{0}, clock_read_time_{0};
#endif

	RS485Interface *rs485;

	FastCRC8 CRC8;

	bool debug_mode = false;
	bool staging_write_ = false;
	WriteKind write_kind_ = WriteKind::ROOM_TEMPERATURE;
	bool write_transmitted_ = false;
	WriteResult write_result_ = WriteResult::IDLE;
	byte write_command_[24] = {};
	byte write_reply_[23] = {};
	int write_command_size_ = 0;
	int write_reply_size_ = 0;
	bool write_header_only_ = false;
	uint32_t write_started_ = 0;
	uint32_t write_sent_ = 0;
	uint32_t bus_frame_time_ = 0;
	bool bus_reply_seen_ = false;
	bool zero_byte_idle_ = false;
	bool idle_tail_since_reply_ = false;
	uint32_t last_nonzero_rx_time_ = 0;
	bool zero_byte_idle_ready_(uint32_t now) const {
		return zero_byte_idle_ && idle_tail_since_reply_ && bus_reply_seen_ &&
		       now - bus_frame_time_ >= 40 && now - bus_frame_time_ < 1000 &&
		       now - last_nonzero_rx_time_ >= 40;
	}
	float write_value_ = 0;
	char write_wait_detail_[128] = {};
	void observe_write_frame_(bool valid_crc);

	// number of bytes in last_message buffer
	int last_message_size = 0;

	// incoming buffer
	byte cz_buf[256];							// incoming RS485 bytes
	uint16_t cz_size = 0;					// #bytes in cz_buf
	uint16_t cz_full_frame_size = -1;	// #bytes in the current frame
	uint32_t last_rx_byte_time_ = 0;

	// frame timestamp
	unsigned long last_valid_frame_timestamp_ = 0;
	bool frame_received = false;			// false until the first valid frame, so last_frame_age() cannot read as "fresh" at boot
	unsigned long last_frame_timestamp = 0;
	TrafficStats traffic_stats_{};
	unsigned long last_reply_frame_timestamp = 0;

	// for debug purpose (see set_grab_buffer() )
	byte *grab_buffer = NULL;
	uint16_t grab_buffer_size = 0;
	uint16_t *grab_buffer_frame_size = NULL;

	// when a packet is processed, input buffer is automatically cleared at end
	// however this action must be disabled when sending a command because we must catch the reply internally
	// WARNING: if this flag is set to true, due to the buffer not being cleared on frame completion
	// all following frames until cz_buf overflow will be corrupted
	bool disable_cz_buf_clear_on_completion = false;

	// RS485 "address of heatpump"
	byte heatpump_addr[4] = { 0x65, 0x6F, 0xDE, 0x02 };
	
	// RS485 "address of this controller"
	byte controller_addr[4] = { 0x45, 0x72, 0x69, 0x63 };		// can be anything but must be uniq on this RS485 bus

	// send a command to the heatpump and wait for the given reply
	// on error, several retries may occur and the command may take up to "timeout" seconds
	bool push_settings(byte *cmd, int cmd_length, byte *expected_reply, int expected_reply_length, int timeout, bool reply_header_check_only = false);
};

#endif
