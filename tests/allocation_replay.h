#pragma once
#include "../components/comfortzone/comfortzone_energy.h"

// Use the same one-second observer as the three ESPHome integrators. Seconds
// without a fresh, complete sample never get charged to the next good frame.
struct AllocationReplay {
  using Op = ComfortzoneOperating170;
  using Observer = esphome::comfortzone::ObservedPower;
  struct Totals {
    Observer heating, water;
    double heat_ws = 0, water_ws = 0;
    void add(const Op::Result &s, uint32_t now) {
      if (std::isfinite(s.heating_input)) {
        assert(s.water_input + s.heating_input == s.input_power);
        assert(s.water_input == 0 || s.heating_input == 0);
      } else {
        assert(std::isnan(s.water_input));
      }
      heat_ws += heating.sample(s.heating_input, now);
      water_ws += water.sample(s.water_input, now);
    }
    double unassigned(double total_ws) const {
      return (total_ws - heat_ws - water_ws) / 3600000.;
    }
  } profile, circuit;
  Observer input, defrost_heater;
  esphome::comfortzone::DefrostStarts starts;
  uint32_t saved = 0;
  bool countdown = false, ramp = false;
  unsigned countdowns = 0, ramps = 0;
  double defrost_ws = 0;
  double total_ws = 0;
  unsigned conflicts = 0, circuit_s = 0;
  bool started = false;
  uint32_t tick = 0;

  void before_frame(comfortzone_heatpump &hp, uint32_t time) {
    if (!started) { tick = time; started = true; }
    // Timestamps within a capture are chronological except for possible
    // subsecond reordering. Bound iteration across missing days of traffic.
    while (int32_t(time - tick) >= 1000) {
      tick += 1000;
      const auto prev = hp.operating_170(tick);
      hp.set_ex50_circuit_allocation(true);
      const auto next = hp.operating_170(tick);
      hp.set_ex50_circuit_allocation(false);
      assert(prev.input_power == next.input_power ||
             (std::isnan(prev.input_power) && std::isnan(next.input_power)));
      assert(prev.mode == next.mode && prev.activity == next.activity);
      assert(prev.heater_destination == next.heater_destination);
      assert(prev.alarm_stop == next.alarm_stop && prev.defrost == next.defrost);
      if (next.allocation == Op::Allocation::CIRCUIT) {
        assert((next.circuit_command == 550 && next.water_input > 0) ||
               (next.circuit_command == 1000 && next.heating_input > 0));
        ++circuit_s;
      }
      if (next.allocation == Op::Allocation::CONFLICT) {
        assert(std::isnan(next.heating_input) && std::isnan(next.water_input));
        ++conflicts;
      }
      using Phase = Op::DefrostPhase;
      starts.sample(saved, 1, next.defrost_known, next.defrost);
      if (next.defrost_known && !next.defrost) countdown = false;
      if (next.defrost) ramp = false;
      if (next.defrost_phase == Phase::RAMP_DOWN) {
        assert(next.defrost_known && !next.defrost);
        if (!ramp) ++ramps;
        ramp = true;
      }
      if (std::isfinite(next.defrost_remaining)) {
        assert(next.defrost && next.defrost_phase == Phase::COUNTDOWN);
        assert(next.defrost_remaining > 0 && next.defrost_remaining <= 110);
        assert(std::isfinite(next.defrost_threshold));
        if (!countdown) ++countdowns;
        countdown = true;
      }
      if (next.defrost_heater_w > 0)
        assert(next.defrost && next.heater_only && next.defrost_heater_w <= 6000);
      defrost_ws += defrost_heater.sample(next.defrost_heater_w, tick);
      total_ws += input.sample(next.input_power, tick);
      profile.add(prev,tick);
      circuit.add(next,tick);
      if (!std::isfinite(next.input_power) && time-tick > 86400000UL)
        tick += ((time-tick)/1000)*1000;
    }
  }
  void report() const {
    assert(profile.unassigned(total_ws) >= 0 && circuit.unassigned(total_ws) >= 0);
    std::cout << "Defrost starts=" << (saved & 1023) << ", ramps=" << ramps
              << ", countdowns=" << countdowns << ", simultaneous heater Wh=" << defrost_ws/3600. << "\n";
    std::cout << "Compressor kWh: total=" << total_ws/3600000.
              << ", unassigned profile=" << profile.unassigned(total_ws)
              << ", unassigned circuit=" << circuit.unassigned(total_ws)
              << ", heating=" << circuit.heat_ws/3600000.
              << ", water=" << circuit.water_ws/3600000.
              << ", circuit s=" << circuit_s << ", conflict s=" << conflicts << "\n";
  }
};
