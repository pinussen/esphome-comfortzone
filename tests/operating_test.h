#pragma once
#include <memory>
#include <cmath>

__attribute__((noinline)) inline void test_operating() {
  auto raw = [](const char *hex) {
    std::vector<byte> bytes;
    for (size_t i=0; hex[i]; i+=2) {
      auto digit = [](char c) { return c <= '9' ? c-'0' : c-'a'+10; };
      bytes.push_back((digit(hex[i])<<4) | digit(hex[i+1]));
    }
    return bytes;
  };
  auto same = [](float a, float b) { return (std::isnan(a) && std::isnan(b)) || a == b; };
  Bus bus;
  std::unique_ptr<comfortzone_heatpump> hp;
  for (const auto &sample : status_cases) {
    if (sample.reset) hp.reset(new comfortzone_heatpump(&bus));
    test_millis += 350;
    bus.feed(raw(sample.hex)); hp->process();
    auto r = hp->operating_170();
    assert(r.mode == sample.mode && r.activity == sample.activity);
    assert(same(r.heating_input, sample.heating) && same(r.water_input, sample.water));
    if (r.mode == CZMD_ROOM_HEATING) assert(r.heating_cop > 0 && std::isnan(r.water_cop));
    if (r.mode == CZMD_HOT_WATER) assert(r.water_cop > 0 && std::isnan(r.heating_cop));
    if (sample.reset) {
      // Partial or corrupted power replies must not establish production.
      auto partial = raw(status_cases[1].hex);
      partial.resize(partial.size()-1); partial[10] = partial.size(); crc(partial);
      // Force an actually incomplete measured range (ending before input power).
      partial.resize(40); partial[10] = 40; crc(partial);
      bus.feed(partial); hp->process();
      auto corrupt = raw(status_cases[1].hex); corrupt.back() ^= 1;
      bus.feed(corrupt); hp->process();
      assert(std::isnan(hp->operating_170().heating_input));
      auto other = raw(status_cases[1].hex); other[6] ^= 1; crc(other);
      bus.feed(other); hp->process();
      other = raw(status_cases[1].hex); other[17] = 9; crc(other);
      bus.feed(other); hp->process();
      assert(std::isnan(hp->operating_170().heating_input));
    }
  }
  assert(bus.writes == 0);
  {
    ComfortzoneOperating170 total;
    assert(std::isnan(total.result(0).input_power));
    total.power(300,2400,0,2400,800,100);
    assert(total.result(100).input_power==800); // no mode needed for measured total
    assert(std::isnan(total.result(100).heating_input));
    assert(total.result(100+ComfortzoneOperating170::MAX_AGE_MS).input_power==800);
    assert(std::isnan(total.result(101+ComfortzoneOperating170::MAX_AGE_MS).input_power));
    total.power(0,0,0,0,65535,16000);
    assert(std::isnan(total.result(16000).input_power));
    total.power(0,0,0,0,0,17000);
    assert(total.result(17000).input_power==0);
    total.power(300,2400,0,2400,800,0xffffff00U);
    assert(total.result(0x100U).input_power==800);
    assert(std::isnan(total.result(0x10000U).input_power));
  }
  {
    // Regression: 0315 carries the heater; 0317 stays zero in the week capture.
    Bus heater_bus;
    comfortzone_heatpump heater(&heater_bus);
    auto frame = raw(status_cases[1].hex);
    const unsigned base = frame[19] | (frame[20] << 8);
    auto put = [&](unsigned addr, unsigned value) {
      frame[21+addr-base]=value & 255; frame[22+addr-base]=value >> 8;
    };
    put(0x315,6000); put(0x317,0); put(0x319,8275);
    crc(frame); heater_bus.feed(frame); heater.process();
    assert(static_cast<int16_t>(heater.comfortzone_status.heatpump_current_add_power)==6000);
    assert(static_cast<bool>(heater.comfortzone_status.additional_power_enabled));
    put(0x315,0); put(0x319,2275); crc(frame);
    heater_bus.feed(frame); heater.process();
    assert(!static_cast<bool>(heater.comfortzone_status.additional_power_enabled));
  }
  {
    ComfortzoneOperating170 observed;
    for (byte first : {byte(0x23),byte(0x30)}) {
      const byte profile[] = {first,0x2a,0,0,0x10};
      observed.status(profile,100); observed.power(300,2400,0,2400,800,200);
      assert(observed.result(200).mode==CZMD_ROOM_HEATING);
      assert(observed.result(200).status_known);
      assert(observed.result(200).raw_status[0]==first);
      assert(!observed.result(201+ComfortzoneOperating170::MAX_AGE_MS).status_known);
      observed.power(300,2400,6000,8400,800,201);
      assert(std::isnan(observed.result(201).heating_input));
    }
    const byte unknown[] = {0x30,0x2c,0,0,0x10};
    observed.status(unknown,300); observed.power(300,2400,0,2400,800,400);
    assert(observed.result(400).mode==CZMD_UNKNOWN);
  }
  {
    ComfortzoneOperating170 cold;
    for (byte destination : {byte(0x2a), byte(0x2e)}) {
      const byte profile[] = {0x38, destination, 0, 0, 0x10};
      cold.status(profile, 100);
      cold.power(477, 3452, 0, 3452, 1407, 200);
      auto r = cold.result(200);
      const bool heating = destination == 0x2a;
      assert(r.mode == (heating ? CZMD_ROOM_HEATING : CZMD_HOT_WATER));
      assert(r.heating_input == (heating ? 1407 : 0));
      assert(r.water_input == (heating ? 0 : 1407));
      cold.power(477, 3452, 500, 3952, 1407, 250);
      r = cold.result(250);
      assert(r.input_power == 1407 && std::isnan(r.heating_input) && std::isnan(r.water_input));
    }
    for (const auto &profile : std::vector<std::vector<byte>>{
           {0x38,0x2c,0,0,0x10}, {0x38,0x3a,0,0,0x10}, {0x38,0x3e,0,0,0x10},
           {0x38,0x2a,0,0,0x16}, {0x38,0x2e,1,0,0x10}}) {
      cold.status(profile.data(), 300);
      cold.power(477, 3452, 0, 3452, 1407, 400);
      const auto r = cold.result(400);
      assert(r.mode == CZMD_UNKNOWN && std::isnan(r.heating_input) && std::isnan(r.water_input));
    }
  }
  const byte heat[] = {0x28,0x2a,0,0,0x10};
  const byte water[] = {0x28,0x2e,0,0,0x10};
  const byte transition[] = {0x28,0xae,0,0,0x10};
  const byte idle[] = {0x28,0x08,0,0,0x10};
  {
    ComfortzoneOperating170 passive;
    const byte heat20[] = {0x20,0x2a,0,0,0x10};
    const byte idle20[] = {0x20,0x08,0,0,0x10};
    const byte unobserved_water20[] = {0x20,0x2c,0,0,0x10};
    passive.status(heat20,100); passive.power(300,2400,0,2400,800,400);
    assert(passive.result(400).mode==CZMD_ROOM_HEATING);
    assert(passive.result(400).heating_input==800);
    assert(std::isnan(passive.result(401+ComfortzoneOperating170::MAX_AGE_MS).heating_input));
    passive.status(idle20,16000); passive.power(0,0,0,0,0,16300);
    assert(passive.result(16300).mode==CZMD_IDLE);
    passive.status(unobserved_water20,17000); passive.power(300,2400,0,2400,800,17300);
    assert(passive.result(17300).mode==CZMD_UNKNOWN);
  }
  // Captured polling gaps must not cause unknown pulses; a changed status
  // still invalidates allocation immediately, and a silent source expires.
  {
    ComfortzoneOperating170 gap;
    gap.status(heat,100); gap.power(300,2400,0,2400,800,400);
    assert(gap.result(30000).heating_input==800);
    assert(gap.result(45100).status_known);
    assert(!gap.result(45101).status_known);
    assert(std::isnan(gap.result(45401).input_power));
    gap.status(water,30100);
    assert(std::isnan(gap.result(30100).water_input));
    gap.power(300,2400,0,2400,800,30400);
    assert(gap.result(30400).water_input==800);
  }
  // A power-only poll retains the established mode; changed or expired
  // status must still establish a new close pair before allocation resumes.
  {
    ComfortzoneOperating170 retained;
    retained.status(heat,100); retained.power(300,2400,0,2400,800,400);
    retained.power(300,2400,0,2400,900,8000);
    assert(retained.result(8000).heating_input==900);
    retained.status(water,9000);
    retained.power(300,2400,0,2400,1000,12000);
    assert(std::isnan(retained.result(12000).water_input));
    retained.status(water,13000); retained.power(300,2400,0,2400,1000,13300);
    assert(retained.result(13300).water_input==1000);
    retained.power(300,2400,0,2400,1000,59000);
    assert(std::isnan(retained.result(59000).water_input));
    retained.status(water,60000); retained.power(300,2400,0,2400,1000,63000);
    assert(std::isnan(retained.result(63000).water_input));
    retained.status(water,64000); retained.power(300,2400,0,2400,1000,64300);
    assert(retained.result(64300).water_input==1000);
  }
  ComfortzoneOperating170 o;
  o.power(300,2400,0,2400,800,1000); assert(std::isnan(o.result(1000).heating_input));
  o.status(heat,1100); assert(std::isnan(o.result(1100).heating_input));
  o.power(300,2400,0,2400,800,1400);
  auto r=o.result(1400); assert(r.heating_input==800 && r.water_input==0 && r.heating_cop==3);
  o.status(water,2000); assert(std::isnan(o.result(2000).heating_input));
  o.power(300,2400,0,2400,800,2300); assert(o.result(2300).water_input==800);
  o.status(water,9000); assert(o.result(9000).water_input==800);
  assert(std::isnan(o.result(2301+ComfortzoneOperating170::MAX_AGE_MS).water_input)); // power expired independently of status
  o.power(300,2400,0,2400,800,18001); assert(o.result(18001).water_input==800); // confirmed unchanged status
  o.status(water,18100); o.power(300,2400,500,2900,800,18400);
  assert(o.result(18400).mode==CZMD_HOT_WATER && std::isnan(o.result(18400).water_input));
  o.power(300,2400,0,2400,0,18500); assert(o.result(18500).mode==CZMD_UNKNOWN);
  o.status(transition,19000); o.power(300,2400,0,2400,800,19300);
  assert(o.result(19300).mode==CZMD_UNKNOWN && !o.result(19300).production_known);
  o.power(0,0,0,0,0,19400); r=o.result(19400);
  assert(r.mode==CZMD_UNKNOWN && r.activity==CZCMP_STOPPED && r.heating_input==0 && r.water_input==0);
  assert(std::isnan(r.heating_cop) && std::isnan(r.water_cop));
  o.status(idle,19500); assert(o.result(19500).mode==CZMD_IDLE);
  assert(!o.result(19401+ComfortzoneOperating170::MAX_AGE_MS).production_known);
  // Unsigned clock arithmetic survives the ESP32 millis wraparound.
  o.status(heat,0xffffff00U); o.power(300,2400,0,2400,800,0x20U);
  assert(o.result(0x100U).heating_input==800);
  assert(std::isnan(o.result(0x10000U).heating_input));
}
