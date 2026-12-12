#pragma once

#include "journal_fixture.h"
#include "../components/comfortzone/comfortzone_alarm.h"

inline void test_alarm_text() {
  using esphome::comfortzone::AlarmText170;
  using esphome::comfortzone::HeaterStageText170;
  ComfortzoneOperating170 mode;
  assert(std::strcmp(HeaterStageText170(mode.result(0)).text, "unknown") == 0);
  mode.outputs(0x301f, 1000);
  assert(std::strcmp(HeaterStageText170(mode.result(1000)).text, "0x1E | 6000 W") == 0);
  assert(std::strcmp(HeaterStageText170(mode.result(47000)).text, "unknown") == 0);
  mode.outputs(0x3010, 48000);
  assert(std::strcmp(HeaterStageText170(mode.result(48000)).text, "0x10") == 0);
  Bus bus;
  comfortzone_heatpump hp(&bus);
  const auto &events = hp.events_170();
  auto read = [&](byte type) {
    for (unsigned index = 0; index < 3; ++index) {
      auto frame = journal_frames[index];
      if (index == 1 && type != 1) {
        frame[21 + 1 + 22 * 14 + 7 - 178] = type;  // modify only the type of the last raise
        crc(frame);
      }
      test_millis += 200;
      bus.feed(frame);
      hp.process();
    }
    test_millis += 6000;
  };
  read(1);
  assert(!events.count() && !hp.events_fresh());
  read(1);
  assert(events.count() == 30 && hp.events_fresh());
  const AlarmText170 first(events);
  assert(std::strcmp(first.last_event, "2026-10-16 07:50:45 | 00 00") == 0);
  assert(std::strcmp(first.time, "2026-10-15 08:54:26") == 0);
  assert(std::strcmp(first.code, "0x01") == 0);
  assert(std::strcmp(first.alarm, "High gas pressure") == 0);
  read(2);
  assert(std::strcmp(AlarmText170(events).alarm, first.alarm) == 0);
  read(2);
  assert(std::strcmp(AlarmText170(events).alarm, "Inverter alarm") == 0);
  read(0x9a);
  read(0x9a);
  const AlarmText170 other(events);
  assert(std::strcmp(other.code, "0x9A") == 0);
  assert(std::strcmp(other.alarm, "Unknown (0x9A)") == 0);
  test_millis += ComfortzoneEvents170::MAX_AGE_MS;
  assert(!hp.events_fresh() && std::strcmp(AlarmText170(events).time, first.time) == 0);
  assert(!bus.writes);
}
