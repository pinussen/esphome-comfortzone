#include "host_bus.h"
#include "zero_idle_test.h"
#include "comfortzone_decoder.h"
#include "frequency_fixture.h"
#include "status_fixture.h"
#include "operating_test.h"
#include "panel_controls_test.h"
#include "allocation_replay.h"
#ifdef TEST_ESPHOME_PROBE
#include "../components/comfortzone/comfortzone_probe.h"
#include "../components/comfortzone/comfortzone_energy.h"
#include "clock_sync_test.h"
#include "alarm_text_test.h"
#endif

int main(int argc, char **argv) {
  test_zero_byte_idle();
  test_operating();
  test_panel_controls();
#ifdef TEST_ESPHOME_PROBE
  test_clock_sync();
  test_alarm_text();
  {
    using esphome::comfortzone::DefrostStarts;
    uint32_t saved = 0;
    DefrostStarts starts;
    assert(std::isnan(starts.sample(saved, 0, true, true)));
    assert(starts.sample(saved, 42, true, true) == 0); // boot during defrost
    assert(starts.sample(saved, 42, true, false) == 0);
    assert(starts.sample(saved, 42, true, true) == 1);
    assert(starts.sample(saved, 42, true, true) == 1);
    assert(starts.sample(saved, 42, true, false) == 1);
    assert(starts.sample(saved, 42, false, false) == 1);
    assert(starts.sample(saved, 42, true, true) == 1); // unobserved transition
    DefrostStarts restarted;
    assert(restarted.sample(saved, 42, true, true) == 1);
    assert(restarted.sample(saved, 43, true, true) == 0);
    assert(restarted.sample(saved, 43, true, false) == 0);
    assert(restarted.sample(saved, 43, true, true) == 1);
  }
  {
    esphome::comfortzone::ObservedPower power;
    assert(power.sample(NAN,0)==0);
    assert(power.sample(800,1000)==0); // no backfill before the first valid observation
    assert(power.sample(800,2000)==800);
    assert(power.sample(NAN,3000)==0);
    assert(power.sample(900,4000)==0); // exclude the missing interval
    assert(power.sample(900,5000)==900);
    assert(power.sample(900,10000)==0); // scheduler gap
    assert(power.sample(900,11000)==900);
    assert(power.sample(-1,12000)==0);
  }
  {
    const std::array<uint8_t,23> captured_read = {0x65,0x6f,0xde,2,0xd3,0x5e,0x41,0x44,0x44,0x52,
      0x17,0x52,1,2,3,4,0x0b,8,0,0xa6,2,2,0x3f};
    assert(esphome::comfortzone::heating_read_probe(true) == captured_read);
    auto alternate = esphome::comfortzone::heating_read_probe(false);
    FastCRC8 c;
    assert(alternate[11] == 'R' && alternate[21] == 2);
    assert(c.maxim(alternate.data(),22) == alternate[22]);
  }
#endif
  {
    // Real v1.70 panel acknowledgement at 27.0 C, from March PCAP.
    Bus bus; comfortzone_heatpump hp(&bus);
    const byte panel[] = {0x41,0x44,0x44,0x52}; hp.set_controller_addr(panel);
    assert(hp.begin_write(Kind::ROOM_TEMPERATURE, 27)); ready(hp, bus);
    test_millis += 40; hp.poll_write();
    const std::vector<byte> captured = {0x41,0x44,0x44,0x52,0x07,0x8a,0x65,0x6f,0xde,0x02,
      0x17,0x77,1,2,3,4,0x0b,8,0,0xa6,2,1,0x45};
    bus.feed(captured); hp.process(); assert(hp.write_result() == Result::SUCCESS);
    assert(static_cast<int16_t>(hp.comfortzone_status.room_heating_setting) == 270);
    assert(hp.begin_write(Kind::ROOM_TEMPERATURE, 30)); ready(hp, bus);
    test_millis += 40; hp.poll_write();
    bus.feed(ack(bus, 0)); hp.process(); assert(hp.write_result() == Result::FAILED);
  }
  {
    Bus bus; comfortzone_heatpump hp(&bus);
    const byte panel[] = {0x41,0x44,0x44,0x52}; hp.set_controller_addr(panel);
    assert(hp.begin_write(Kind::ROOM_TEMPERATURE, 30)); ready(hp, bus);
    test_millis += 40; hp.poll_write(); assert(bus.writes == 1);
    assert(std::memcmp(bus.sent.data()+6, panel, 4) == 0);
    const byte other[] = {1,2,3,4}; hp.set_controller_addr(other);
    bus.feed(ack(bus)); hp.process(); assert(hp.write_result() == Result::SUCCESS);
  }
  {
    Bus bus; comfortzone_heatpump hp(&bus); hp.begin();
    assert(hp.begin_write(Kind::ROOM_TEMPERATURE, 30)); ready(hp, bus);
    test_millis += 120;
    bus.feed({0}); hp.process(); hp.poll_write();
    assert(bus.writes == 0); // Zero-valued bytes alone never prove an idle bus.
    bus.physical_idle_break = true;
    bus.feed({0}); hp.process(); hp.poll_write();
    assert(bus.writes == 1); // Ignore only the idle tail, not legitimate payload zeros.
    bus.feed(ack(bus)); hp.process(); assert(hp.write_result() == Result::SUCCESS);
  }
  {
    Bus bus; comfortzone_heatpump hp(&bus);
    assert(hp.begin_write(Kind::ROOM_TEMPERATURE, 30)); ready(hp, bus);
    test_millis += 120; bus.physical_idle_break = true;
    bus.feed({0x65,0x6f,0xde,0x02}); hp.process(); hp.poll_write();
    assert(bus.writes == 0); // Never discard a possible controller request.
    test_millis += 100; hp.process(); hp.poll_write(); assert(bus.writes == 0);
  }
  {
    // Live bus regression: trailing zero bytes remained as a 20-byte invalid
    // header forever and prevented every write, even across multi-second gaps.
    Bus bus; comfortzone_heatpump hp(&bus); hp.begin();
    assert(hp.begin_write(Kind::ROOM_TEMPERATURE, 30));
    ready(hp, bus);
    bus.feed(std::vector<byte>(20, 0)); hp.process();
    for (int i = 0; i < 3; ++i) {
      test_millis += 50;
      bus.feed(std::vector<byte>(1, 0)); hp.process(); hp.poll_write();
      assert(bus.writes == 0); // Ongoing raw traffic must never count as quiet.
    }
    test_millis += 99; hp.process(); hp.poll_write(); assert(bus.writes == 0);
    test_millis++; hp.process(); hp.poll_write(); assert(bus.writes == 1);
    bus.feed(ack(bus)); hp.process(); assert(hp.write_result() == Result::SUCCESS);
  }
  {
    // A stalled possible controller request is ambiguous, unlike invalid noise.
    // Discarding it must revoke the previous reply's permission to transmit.
    Bus bus; comfortzone_heatpump hp(&bus);
    assert(hp.begin_write(Kind::ROOM_TEMPERATURE, 30)); ready(hp, bus);
    auto query = pump_reply(); query.resize(23); query[10] = 23; query[11] = 'R'; crc(query);
    bus.feed(std::vector<byte>(query.begin(), query.begin()+15)); hp.process();
    test_millis += 100; hp.process(); hp.poll_write(); assert(bus.writes == 0);
    ready(hp, bus); test_millis += 40; hp.poll_write(); assert(bus.writes == 1);
  }
  {
    Bus bus; comfortzone_heatpump hp(&bus); hp.begin();
    int updates = 0;
    hp.comfortzone_status.room_heating_setting.subscribe([](int16_t, void *p) {
      ++*static_cast<int *>(p);
    }, &updates);
    assert(hp.begin_write(Kind::ROOM_TEMPERATURE, 21.5f));
    assert(updates == 0);
    assert(!hp.begin_write(Kind::ROOM_TEMPERATURE, 22));
    hp.poll_write(); assert(bus.writes == 0); // No traffic: never send blindly.
    ready(hp, bus);
    test_millis += 39; hp.poll_write(); assert(bus.writes == 0);
    test_millis++; hp.poll_write(); assert(bus.writes == 1 && !bus.sending);
    assert(bus.sent[21] == 215 && bus.sent[22] == 0);
    auto wrong = ack(bus); wrong[0] ^= 1; crc(wrong);
    bus.feed(wrong); hp.process(); assert(hp.write_busy());
    auto broken = ack(bus); broken.back() ^= 1;
    bus.feed(broken); hp.process(); assert(hp.write_busy());
    bus.feed(ack(bus)); hp.process();
    assert(hp.write_result() == Result::SUCCESS && updates == 1);
    assert(static_cast<int16_t>(hp.comfortzone_status.room_heating_setting) == 215);
    assert(!hp.begin_write(Kind::ROOM_TEMPERATURE, std::numeric_limits<float>::quiet_NaN()));
    assert(!hp.begin_write(Kind::ROOM_TEMPERATURE, 51));
    assert(!hp.begin_write(Kind::SENSOR_OFFSET, 0, 8));
    assert(!hp.begin_write(Kind::HOLIDAY_DAYS, 1));
    // Unmapped registers must fail without sending guessed addresses.
    assert(!hp.begin_write(Kind::SENSOR_OFFSET, -1.5f, 3));
  }
  {
    Bus bus; comfortzone_heatpump hp(&bus);
    test_millis = 0xfffffff0U;
    assert(hp.begin_write(Kind::ROOM_TEMPERATURE, 20));
    test_millis += 14999; hp.poll_write(); assert(hp.write_busy());
    test_millis++; hp.poll_write();
    assert(hp.write_result() == Result::FAILED && bus.writes == 0);
    assert(!hp.write_transmitted());
    assert(hp.begin_write(Kind::ROOM_TEMPERATURE, 20));
    ready(hp, bus); test_millis += 40; hp.poll_write();

    test_millis += 200; hp.poll_write();
    assert(hp.write_result() == Result::FAILED && !bus.sending);
    bus.feed(ack(bus)); hp.process();
    assert(hp.write_result() == Result::FAILED); // Late ack cannot revive request.
    assert(hp.write_transmitted());
    assert(bus.writes == 1); // No automatic resend after an ambiguous timeout.
  }
  {
    Bus bus; comfortzone_heatpump hp(&bus);
    assert(hp.begin_write(Kind::ROOM_TEMPERATURE, 20));
    ready(hp, bus); test_millis += 40; hp.poll_write();
    bus.feed(ack(bus, 0xff)); hp.process();
    assert(hp.write_result() == Result::FAILED);
    assert(hp.begin_write(Kind::FIREPLACE, 1));
    ready(hp, bus); test_millis += 40; hp.poll_write();
    bus.feed(ack(bus, 4)); hp.process(); assert(hp.write_result() == Result::SUCCESS);
  }
  {
    // Regression: raw logging used to overflow its 256-byte stack buffer.
    Bus bus; comfortzone_heatpump hp(&bus);
    auto long_frame = pump_reply();
    long_frame.resize(255, 0xaa); long_frame[10] = 255; crc(long_frame);
    bus.feed(long_frame);
    assert(hp.process() == comfortzone_heatpump::PFT_REPLY);
  }
  {
    // A partial frame or a controller query must prevent transmission.
    Bus bus; comfortzone_heatpump hp(&bus);
    assert(hp.begin_write(Kind::ROOM_TEMPERATURE, 20));
    ready(hp, bus);
    auto query = pump_reply(); query.resize(23); query[10] = 23; query[11] = 'R'; crc(query);
    bus.feed(std::vector<byte>(query.begin(), query.begin() + 5)); hp.process();
    test_millis += 50; hp.poll_write(); assert(bus.writes == 0);
    bus.feed(std::vector<byte>(query.begin() + 5, query.end())); hp.process();
    test_millis += 50; hp.poll_write(); assert(bus.writes == 0);
    ready(hp, bus); test_millis += 40; hp.poll_write(); assert(bus.writes == 1);
  }
  {
    // A short settings reply follows a larger frame in the same RX buffer.
    // Bytes beyond its advertised length must never become a temperature.
    Bus bus; comfortzone_heatpump hp(&bus);
    int hot_updates = 0, filter_updates = 0;
    hp.comfortzone_status.hot_water_setting.subscribe([](int16_t value, void *p) {
      assert(value == 531); ++*static_cast<int *>(p);
    }, &hot_updates);
    hp.comfortzone_status.fan_time_to_filter_change.subscribe([](uint16_t value, void *p) {
      assert(value == 4); ++*static_cast<int *>(p);
    }, &filter_updates);
    auto poison = pump_reply(); poison.resize(255, 0x6a); poison[10] = 255; crc(poison);
    bus.feed(poison); hp.process();
    auto settings = pump_reply(); settings.resize(121, 0);
    settings[10] = 121; settings[18] = 0; settings[19] = 0xd2; settings[20] = 3;
    settings[47] = 0xbc; settings[48] = 2; // Extra hot water: 70 C, not normal target.
    settings[92] = 4; settings[93] = 0; crc(settings);
    bus.feed(settings); hp.process();
    assert(filter_updates == 1 && hot_updates == 0);
    settings.resize(100); settings[10] = 100; crc(settings);
    bus.feed(settings); hp.process(); assert(filter_updates == 2 && hot_updates == 0);
    // The actual 193-byte v170 settings message is not the 200-byte v180 layout.
    settings.resize(193, 0); settings[10] = 193; settings[19] = 0x20;
    settings[104] = 0x13; settings[105] = 0x02; // Panel-confirmed HW setting: 53.1 C.
    settings[123] = 0xff; settings[124] = 0x6a; // Old decode: 2739.1 C.
    crc(settings); bus.feed(settings); hp.process(); assert(hot_updates == 1);
    settings[104] = 0xff; settings[105] = 0xff;
    crc(settings); bus.feed(settings); hp.process(); assert(hot_updates == 1);
    settings.resize(121); settings[10] = 121; settings[19] = 0xd2;
    crc(settings); bus.feed(settings); hp.process(); assert(hot_updates == 1);
    assert(static_cast<int16_t>(hp.comfortzone_status.hot_water_setting) == 531);
    settings.resize(192, 0); settings[10] = 192; settings[19] = 0x20;
    settings[104] = 0x13; settings[105] = 0x02;
    crc(settings); bus.feed(settings); hp.process(); assert(hot_updates == 2);
  }
  {
    // Captured 2026-10-24, idle-edge/capture.pcap: frequent 01 04 00
    // reply works without ever receiving a large 01 00 00 snapshot.
    Bus bus; comfortzone_heatpump hp(&bus);
    int updates = 0;
    hp.comfortzone_status.sensors_te24_hot_water_temp.subscribe([](int16_t v, void *p) {
      assert(v == 517); ++*static_cast<int *>(p);
    }, &updates);
    std::vector<byte> f = {
      0x41,0x44,0x44,0x52,0x07,0x8a,0x65,0x6f,0xde,0x02,0x76,0x72,0x01,0x02,0x03,0x04,
      0x0b,0x08,0x01,0x04,0x00,0x17,0x1e,0x1f,0x18,0x0a,0x1a,0x06,0x00,0x17,0x1e,0x1f,
      0x00,0x00,0x40,0x00,0x40,0x00,0x00,0x00,0x28,0x08,0x00,0x00,0x10,0x00,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x41,0x19,
      0xfc,0x19,0xfc,0x67,0x00,0x6a,0x01,0x0a,0x01,0xef,0x00,0xc9,0x01,0x6f,0x01,0x41,
      0x00,0x21,0x00,0x22,0xfc,0x22,0xfc,0x05,0x01,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,
      0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,
      0xfc,0x22,0xfc,0x05,0x02,0x1c};
    bus.feed(f); assert(hp.process() == comfortzone_heatpump::PFT_REPLY);
    auto &s = hp.comfortzone_status;
    assert(updates == 1);
    assert(static_cast<int16_t>(s.sensors_te0_outdoor_temp) == 103);
    assert(static_cast<int16_t>(s.sensors_te1_flow_water) == 362);
    assert(static_cast<int16_t>(s.sensors_te2_return_water) == 266);
    assert(static_cast<int16_t>(s.sensors_te3_indoor_temp) == 239);
    assert(static_cast<int16_t>(s.sensors_te4_hot_gas_temp) == 457);
    assert(static_cast<int16_t>(s.sensors_te5_exchanger_out) == 367);
    assert(static_cast<int16_t>(s.sensors_te6_evaporator_in) == 65);
    assert(static_cast<int16_t>(s.sensors_te7_exhaust_air) == 33);
    f.back() ^= 1; bus.feed(f); hp.process(); assert(updates == 1);
    f.resize(28); f[10] = 28; crc(f); // Clock-only reply at same address.
    bus.feed(f); hp.process(); assert(updates == 1);
    f.resize(117, 0x6a); f[10] = 117; crc(f); // TE24 cut in half.
    bus.feed(f); hp.process(); assert(updates == 1);
    f.resize(118); f[10] = 118; f[17] = 9; crc(f); // Other protocol.
    bus.feed(f); hp.process(); assert(updates == 1);
    assert(bus.writes == 0);
  }
  {
    Bus bus; comfortzone_heatpump hp(&bus);
    int updates = 0;
    hp.comfortzone_status.compressor_energy.subscribe([](uint32_t v, void *p) {
      assert(v == 7030626); ++*static_cast<int *>(p);
    }, &updates);
    auto f = pump_reply(); bus.feed(f); hp.process();
    assert(updates == 1);
    auto &s = hp.comfortzone_status;
    assert(static_cast<uint32_t>(s.add_energy) == 632948);
    assert(static_cast<uint32_t>(s.hot_water_energy) == 1227234);
    assert(static_cast<uint32_t>(s.compressor_runtime) == 1537150);
    assert(static_cast<uint32_t>(s.total_runtime) == 4415444);
    f.resize(41); f[10] = 41; crc(f);
    bus.feed(f); hp.process(); assert(updates == 2 && bus.writes == 0);
    assert(static_cast<uint32_t>(s.total_runtime) == 4415444);
  }

  {
    // Commands publish only after a matching ACK, never during staging.
    for (auto setting : std::vector<std::pair<Kind,float>>{
         {Kind::HOT_WATER_TEMPERATURE,53.1f}, {Kind::FAN_SPEED,2},
         {Kind::HEATING_CURVE,5}, {Kind::EXTRA_HOT_WATER,1}}) {
      Bus bus; comfortzone_heatpump hp(&bus);
      assert(hp.begin_write(setting.first, setting.second));
      assert(!hp.comfortzone_status.hot_water_setting.has_value());
      assert(!hp.comfortzone_status.fan_speed.has_value());
      assert(!hp.comfortzone_status.heating_curve.has_value());
      assert(!hp.comfortzone_status.extra_hot_water_setting.has_value());
      ready(hp,bus); test_millis+=40; hp.poll_write(); assert(bus.writes==1);
      if (setting.first==Kind::HOT_WATER_TEMPERATURE) {
        assert(bus.sent[19]==0x73 && bus.sent[20]==3);
        assert(bus.sent[21]==0x13 && bus.sent[22]==2);
      }
      // Extra-HW reply contains status bits rather than the write-mask byte.
      if (setting.first==Kind::HOT_WATER_TEMPERATURE) {
        // Actual EX50 reply to 53.1 C, 2026-10-25, controller address Eric.
        bus.feed({0x45,0x72,0x69,0x63,0xae,0x23,0x65,0x6f,0xde,2,0x17,0x77,
                  1,2,3,4,0x0b,8,0,0x73,3,2,0xda});
      } else bus.feed(ack(bus,setting.first==Kind::EXTRA_HOT_WATER ? 8 : -1));
      hp.process();
      assert(hp.write_result()==Result::SUCCESS);
      if (setting.first==Kind::HOT_WATER_TEMPERATURE) assert(hp.comfortzone_status.hot_water_setting==531);
      if (setting.first==Kind::FAN_SPEED) assert(hp.comfortzone_status.fan_speed==2);
      if (setting.first==Kind::HEATING_CURVE) assert(hp.comfortzone_status.heating_curve==5);
      if (setting.first==Kind::EXTRA_HOT_WATER) assert(!hp.comfortzone_status.extra_hot_water_setting.has_value());
    }
    Bus bus; comfortzone_heatpump hp(&bus);
    for (auto kind : {Kind::FAN_SPEED,Kind::HEATING_CURVE,Kind::EXTRA_HOT_WATER}) {
      assert(!hp.begin_write(kind,1.5f)); assert(!hp.begin_write(kind,-1));
      assert(!hp.begin_write(kind,std::numeric_limits<float>::infinity()));
    }
    assert(!hp.begin_write(Kind::FAN_SPEED,0)); assert(!hp.begin_write(Kind::FAN_SPEED,4));
    assert(!hp.begin_write(Kind::HEATING_CURVE,0));
    assert(!hp.begin_write(Kind::HEATING_CURVE,11)); assert(!hp.begin_write(Kind::EXTRA_HOT_WATER,2));
    assert(bus.writes==0);
  }
  {
    // A field may arrive in any overlapping range, but never from stale bytes.
    Bus bus; comfortzone_heatpump hp(&bus);
    auto reply=[&](int bank,int address,std::vector<byte> data) {
      auto f=pump_reply(); f.resize(22+data.size()); f[10]=f.size();
      f[18]=bank; f[19]=address; f[20]=address>>8;
      std::copy(data.begin(),data.end(),f.begin()+21); crc(f); return f;
    };
    auto feed=[&](std::vector<byte> f) { bus.feed(f); hp.process(); };
    auto &s=hp.comfortzone_status;
    assert(!s.hot_water_setting.has_value()); assert(static_cast<int16_t>(s.hot_water_setting)==0);
    feed(reply(0,0x373,{0x13})); feed(reply(0,0x374,{2}));
    assert(!s.hot_water_setting.has_value());
    feed(reply(0,0x372,{0,0x13,2})); assert(s.hot_water_setting==531);
    auto wrong=reply(0,0x373,{0xf4,1}); wrong[6]^=1; crc(wrong); feed(wrong);
    assert(s.hot_water_setting==531);
    feed(reply(0,0x2a5,{5,0x40,1})); assert(s.heating_curve==5 && s.room_heating_setting==320);
    feed(reply(0,0x3fa,{3,0x66,3})); assert(s.fan_speed==3 && s.normal_fan_speed==870);
    feed(reply(1,0x46,{0x22,0xfc})); assert(s.sensors_te10_temp==-990);
    feed(reply(1,4,{23,59,59,29,2,24})); assert(s.year==2024 && s.day==29);
    feed(reply(1,4,{23,59,59,29,2,25})); assert(s.year==2024); // Invalid non-leap date.
    feed(reply(1,4,{24,0,0,1,1,26})); assert(s.year==2024);
    feed(reply(5,0x2c,{0xff,0xff,0xff,0xff})); assert(s.compressor_energy==0xffffffffU);
    // The schema must preserve signed raw values, bounds and field completeness.
    feed(reply(1,0x32,{0x85,0xff})); assert(s.sensors_te0_outdoor_temp==-123);
    feed(reply(0,0x3ec,{0x85,0xff})); assert(s.hot_water_extra_setting==-123);
    feed(reply(0,0x2a5,{0})); feed(reply(0,0x2a5,{11})); assert(s.heating_curve==5);
    feed(reply(0,0x2a6,{99,0})); feed(reply(0,0x2a6,{0xf5,1})); assert(s.room_heating_setting==320);
    feed(reply(0,0x373,{0xe9,3})); assert(s.hot_water_setting==531);
    feed(reply(5,0x2c,{1,2,3})); feed(reply(5,0x2f,{4})); assert(s.compressor_energy==0xffffffffU);
    auto other_version=reply(1,0x32,{0,0}); other_version[17]=9; crc(other_version); feed(other_version);
    assert(s.sensors_te0_outdoor_temp==-123);
    feed(reply(0,0x32,{0,0})); assert(s.sensors_te0_outdoor_temp==-123);
    feed(reply(1,0xffff,{1,2,3})); assert(s.sensors_te0_outdoor_temp==-123);
    // Partial range fuzz: sanitizers verify every advertised payload length.
    for (int bank : {0,1,3,5,255}) for (int size=0;size<=233;++size)
      feed(reply(bank,bank==0 ? 0x2a0 : 0,std::vector<byte>(size,0x6a)));
    assert(bus.writes==0);
  }
  {
    // Actual ~7-second polling periods exceed the former five-second queue limit.
    Bus bus; comfortzone_heatpump hp(&bus);
    assert(hp.begin_write(Kind::HOT_WATER_TEMPERATURE,53.1f));
    test_millis+=7000; hp.poll_write(); assert(hp.write_busy() && bus.writes==0);
    ready(hp,bus); test_millis+=40; hp.poll_write(); assert(bus.writes==1);
    bus.feed(ack(bus)); hp.process(); assert(hp.write_result()==Result::SUCCESS);
  }
  {
    // Captured heating -> extra hot water ramp -> hot water -> zero output.
    // Old 01:02d5 stays at 29.3 Hz; actual 01:02e9 follows the pump panel.
    Bus bus; comfortzone_heatpump hp(&bus);
    for (const auto &sample : frequency_cases) {
      bus.feed(sample.raw); hp.process();
      assert(hp.comfortzone_status.heatpump_current_compressor_frequency == sample.frequency);
      // Rebase the same observed bytes into a full legacy 01:02c7 reply.
      auto full = sample.raw;
      full.erase(full.begin()+21, full.begin()+21+0x13);
      full.pop_back(); full.resize(sizeof(R_REPLY_STATUS_06_V170),0);
      full[10]=full.size(); full[19]=0xc7; crc(full);
      Bus legacy_bus; comfortzone_heatpump legacy(&legacy_bus);
      czdec::reply_r_status_06_v170(&legacy, nullptr, reinterpret_cast<R_REPLY *>(full.data()));
      assert(legacy.comfortzone_status.heatpump_current_compressor_frequency == sample.frequency);
    }
    auto partial = pump_reply(); partial.resize(23); partial[10]=23;
    partial[18]=1; partial[19]=0xe9; partial[20]=2; partial[21]=0xff; crc(partial);
    bus.feed(partial); hp.process();
    assert(hp.comfortzone_status.heatpump_current_compressor_frequency == 0);
    partial[19]=0xea; crc(partial); bus.feed(partial); hp.process();
    assert(hp.comfortzone_status.heatpump_current_compressor_frequency == 0);
    assert(bus.writes == 0 && !bus.sending);
  }
  {
    Bus bus; comfortzone_heatpump hp(&bus);
    assert(!hp.begin_write(Kind::HOUR,24));
    assert(!hp.begin_write(Kind::HOUR,-1));
    assert(!hp.begin_write(Kind::MINUTE,60));
    assert(!hp.begin_write(Kind::MINUTE,10.5f));
    assert(!hp.begin_write(Kind::MINUTE,NAN));
    assert(!hp.begin_write(Kind::MINUTE,256));
    for (auto kind : {Kind::HOUR,Kind::MINUTE}) {
      assert(hp.begin_write(kind,20)); ready(hp,bus); test_millis+=40; hp.poll_write();
      assert(bus.sent.size()==23 && bus.sent[11]=='W' && bus.sent[18]==1);
      assert(bus.sent[19]==(kind==Kind::HOUR?4:5) && bus.sent[20]==0 && bus.sent[21]==20);
      // Captured hour ACK, 2026-10-25 20:57:35; see v170_clock_write_fixtures.json.
      const std::vector<byte> hour_ack={0x45,0x72,0x69,0x63,0xae,0x23,0x65,0x6f,0xde,0x2,0x17,0x77,0x1,0x2,0x3,0x4,0xb,0x8,0x1,0x4,0x0,0x14,0xd5};
      bus.feed(kind==Kind::HOUR ? hour_ack : ack(bus)); hp.process();
      assert(hp.write_result()==Result::SUCCESS);
      assert(hp.clock_read_sequence()==0 && !hp.comfortzone_status.hour.has_value());
    }
    auto clock=pump_reply(); clock.resize(28); clock[10]=28; clock[18]=1; clock[19]=4; clock[20]=0;
    const byte bytes[]={20,20,8,25,10,26}; std::memcpy(clock.data()+21,bytes,6); crc(clock);
    test_millis+=100; bus.feed(clock); hp.process();
    assert(hp.clock_read_sequence()==1 && hp.clock_read_time()==test_millis);
    assert(hp.clock_read_age()==0); // internal epoch; no ESPHome tick subtraction
    test_millis+=30001; assert(hp.clock_read_age()==30001);
    assert(hp.comfortzone_status.hour==20 && hp.comfortzone_status.minute==20);
    test_millis=0xfffffff0U; bus.feed(clock); hp.process();
    const auto sequence=hp.clock_read_sequence();
    test_millis+=40; assert(hp.clock_read_age()==40);
    clock[24]=32; crc(clock); bus.feed(clock); hp.process(); assert(hp.clock_read_sequence()==sequence);
    clock[24]=25; clock.back()^=1; bus.feed(clock); hp.process(); assert(hp.clock_read_sequence()==sequence);
  }
  {
    // Live 2026-10-25 minute write and independent readback; no optimistic cache.
    Bus bus; comfortzone_heatpump hp(&bus);
    assert(hp.begin_write(Kind::MINUTE,3)); ready(hp,bus); test_millis+=40; hp.poll_write();
    const std::vector<byte> captured_ack={0x45,0x72,0x69,0x63,0xae,0x23,0x65,0x6f,0xde,0x2,0x17,0x77,0x1,0x2,0x3,0x4,0xb,0x8,0x1,0x5,0x0,0x3,0x60};
    bus.feed(captured_ack); hp.process(); assert(hp.write_result()==Result::SUCCESS);
    assert(hp.clock_read_sequence()==0);
    const std::vector<byte> captured_clock={0x41,0x44,0x44,0x52,0x7,0x8a,0x65,0x6f,0xde,0x2,0x76,0x72,0x1,0x2,0x3,0x4,0xb,0x8,0x1,0x4,0x0,0x15,0x3,0x24,0x19,0xa,0x1a,0x7,0x0,0x15,0x3,0x24,0x0,0x0,0x40,0x0,0x40,0x0,0x0,0x0,0x28,0x1a,0x0,0x0,0x16,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x41,0x19,0xfc,0x19,0xfc,0x5e,0x0,0x1,0x1,0xb,0x1,0xec,0x0,0x15,0x1,0xc,0x1,0x52,0x0,0x83,0x0,0x22,0xfc,0x22,0xfc,0x5,0x1,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0x22,0xfc,0xf,0x2,0x14};
    test_millis+=100; bus.feed(captured_clock); hp.process();
    assert(hp.clock_read_sequence()==1 && hp.clock_read_age()==0);
    assert(hp.comfortzone_status.hour==21 && hp.comfortzone_status.minute==3);
  }
  {
    Bus bus; comfortzone_heatpump hp(&bus);
    auto send = [&](std::vector<byte> frame) { bus.feed(frame); hp.process(); };
    auto known=pump_reply(); send(known);
    auto unknown=known; unknown[18]=0xfe; crc(unknown); send(unknown);
    auto other=known; other[6]^=1; crc(other); send(other);
    auto request=unknown; request[11]='R'; crc(request); send(request);
    auto write=unknown; write[11]='W'; crc(write); send(write);
    auto reply=unknown; reply[11]='w'; crc(reply); send(reply);
    auto corrupt=known; corrupt.back()^=1; send(corrupt);
    bus.feed({0,0,0}); hp.process(); // incomplete/noise is not a frame
    const auto &t=hp.traffic_stats();
    assert(t.frames==7 && t.crc_errors==1);
    assert(t.read_requests==1 && t.write_requests==1 && t.write_replies==1);
    assert(t.read_replies==3 && t.decoded_read_replies==1 && t.unhandled_read_replies==2);
    assert(t.frames==t.crc_errors+t.read_requests+t.write_requests+t.read_replies+t.write_replies);
  }
  size_t replayed = 0;
  for (int file = 1; file < argc; ++file) {
    // Separate captures may be days apart or come from different pumps.
    Bus bus; comfortzone_heatpump hp(&bus);
    AllocationReplay allocation;
    std::ifstream input(argv[file], std::ios::binary);
    assert(input.is_open());
    unsigned alarm_stops = 0, journal_reads = 0, heater_only = 0, defrost = 0;
    unsigned heater_water = 0, heater_room = 0;
    byte head[6];
    while (input.read(reinterpret_cast<char *>(head), sizeof(head))) {
      test_millis = uint32_t(head[0]) | uint32_t(head[1]) << 8 |
                    uint32_t(head[2]) << 16 | uint32_t(head[3]) << 24;
      const unsigned size = head[4] | head[5] << 8;
      allocation.before_frame(hp, test_millis);
      std::vector<byte> f(size);
      assert(input.read(reinterpret_cast<char *>(f.data()), size));
      bus.feed(f);
      while (bus.available()) hp.process();
      hp.poll_write(); ++replayed;
      const auto status = hp.operating_170();
      if (hp.events_fresh()) ++journal_reads;
      if (status.alarm_stop) {
        assert(status.alarm_stop_known && hp.events_fresh() && status.activity == CZCMP_STOPPED);
        assert(hp.events_170().newest()->raised() && !status.defrost);
        ++alarm_stops;
      }
      if (status.heater_only) {
        assert(status.heater_only_known && status.activity == CZCMP_STOPPED);
        ++heater_only;
      }
      if (status.heater_destination == CZMD_HOT_WATER || status.heater_destination == CZMD_ROOM_HEATING) {
        assert(status.demand_known && status.stage_mask_known && status.heater_stage_mask);
        assert(status.heater_only_known);
        assert(std::isnan(status.heating_input) && std::isnan(status.water_input));
        if (status.heater_destination == CZMD_HOT_WATER) {
          assert(status.water_demand);
          ++heater_water;
        } else {
          assert(status.heating_demand && !status.water_demand);
          ++heater_room;
        }
      }
      if (status.defrost) ++defrost;
    }
    assert(bus.writes == 0);
    std::cout << "Capture " << file << ", samples after each datagram: fresh journal=" << journal_reads
              << ", suspected stop=" << alarm_stops << ", heater only=" << heater_only
              << ", heater water=" << heater_water << ", heater room=" << heater_room
              << ", defrost=" << defrost << ", records=" << hp.events_170().count() << "\n";
    allocation.report();
  }
  std::cout << "Write tests passed; replayed " << replayed << " captured frames\n";
}
