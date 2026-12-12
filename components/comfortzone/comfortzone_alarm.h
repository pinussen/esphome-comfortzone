#pragma once

#include "comfortzone_events_v170.h"
#include "comfortzone_operating_v170.h"
#include <cstdio>

namespace esphome::comfortzone {

// Keep this as text. It cross-checks the normal power meter on a 6 kW EX50
// and must never add another source to an energy sum.
struct HeaterStageText170 {
  char text[24]{"unknown"};
  explicit HeaterStageText170(const ComfortzoneOperating170::Result &result) {
    if (!result.stage_mask_known) return;
    const unsigned mask = result.heater_stage_mask;
    const int watts = ComfortzoneOperating170::ex50_stage_watts(mask);
    if (watts < 0)
      std::snprintf(text, sizeof(text), "0x%02X", mask);
    else
      std::snprintf(text, sizeof(text), "0x%02X | %d W", mask, watts);
  }
};

// Keep the event kind and alarm type separate. Pump time is a local wall
// clock. Do not assign a time zone or substitute ESP/HA receipt time.
struct AlarmText170 {
  char last_event[36]{};
  char alarm[32]{"None"};
  char code[5]{"None"};
  char time[26]{"None"};

  explicit AlarmText170(const ComfortzoneEvents170 &log) {
    if (const auto *event = log.newest()) {
      char stamp[26];
      format_time(stamp, *event);
      std::snprintf(last_event, sizeof(last_event), "%s | %02X %02X", stamp,
                    unsigned(event->kind), unsigned(event->code));
    }
    if (const auto *event = log.last_alarm()) {
      format_time(time, *event);
      std::snprintf(code, sizeof(code), "0x%02X", unsigned(event->code));
      if (const auto *name = event->alarm_name())
        std::snprintf(alarm, sizeof(alarm), "%s", name);
      else
        std::snprintf(alarm, sizeof(alarm), "Unknown (%s)", code);
    }
  }

 private:
  static void format_time(char (&dest)[26], const ComfortzoneEvents170::Event &event) {
    std::snprintf(dest, sizeof(dest), "%04u-%02u-%02u %02u:%02u:%02u",
                  2000u + event.year, unsigned(event.month), unsigned(event.day),
                  unsigned(event.hour), unsigned(event.minute), unsigned(event.second));
  }
};

}  // namespace esphome::comfortzone
