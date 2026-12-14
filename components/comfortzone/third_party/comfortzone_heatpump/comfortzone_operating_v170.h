#pragma once

#include "comfortzone_status.h"
#include <cmath>
#include <cstdint>
#include <cstring>

// Correlate complete status and power replies. A heating/water request alone
// does not prove production. No generic bit interpretation for unknown states.
class ComfortzoneOperating170 {
public:
    // EX50 replies normally repeat every 7 s, but observed gaps reach 29.24 s.
    // Allow missed polling cycles, while still expiring a silent source.
    static constexpr uint32_t MAX_AGE_MS = 45000;
    static constexpr uint32_t PAIR_WINDOW_MS = 2000;
    static constexpr uint32_t SETTINGS_MAX_AGE_MS = 90000;
    static constexpr uint16_t NO_COMMAND = 0xffff;
    enum class Allocation : byte { NONE, STOPPED, PROFILE, CIRCUIT, CONFLICT };

    enum class DefrostPhase : byte { UNKNOWN, INACTIVE, RAMP_DOWN, DEFROST, COUNTDOWN };

    struct Result {
        bool status_known = false;
        byte raw_status[5]{};
        COMFORTZONE_MODE mode = CZMD_UNKNOWN;
        COMFORTZONE_COMPRESSOR_ACTIVITY activity = CZCMP_UNKNOWN;
        bool production_known = false;
        bool defrost_known = false, defrost = false;
        DefrostPhase defrost_phase = DefrostPhase::UNKNOWN;
        float defrost_threshold = NAN; // estimated TE7 threshold in degrees C
        float defrost_remaining = NAN; // only during the confirmed final countdown
        float defrost_heater_w = NAN;  // simultaneous heater use, not a new load
        bool demand_known = false, heating_demand = false, water_demand = false;
        bool water_compressor_request = false;
        bool cold_weather = false, day_period_known = false, day_period = false;
        bool scheduled_start_known = false, scheduled_start = false;
        bool stage_mask_known = false;
        byte heater_stage_mask = 0;
        // Same word and freshness as the stage mask. These are control
        // outputs, not proof of movement, compressor power or heat delivery.
        bool water_output = false, compressor_output = false;
        // Diagnostic estimate only. Independent of compressor accounting.
        COMFORTZONE_MODE heater_destination = CZMD_UNKNOWN;
        bool heater_only_known = false, heater_only = false;
        bool alarm_stop_known = false, alarm_stop = false;
        float input_power = NAN;
        float heating_input = NAN, water_input = NAN;
        float heating_cop = NAN, water_cop = NAN;
        Allocation allocation = Allocation::NONE;
        uint16_t circuit_command = NO_COMMAND; // candidate, tenths of a percent
    };

    // flags, when present, covers all four bytes 01:0013..0016.
    void status(const byte *bytes, uint32_t now, const byte *flags = nullptr,
                const byte *temperatures = nullptr) {
        // TE3 and TE7 must come from this same status reply.
        room_ = temperatures ? int16_t(temperatures[0] | (temperatures[1] << 8)) : 0;
        exhaust_ = temperatures ? int16_t(temperatures[8] | (temperatures[9] << 8)) : 0;
        // Fireplace mode can cause the very same stop profile as an alarm.
        // Require flags from this status reply for the diagnostic.
        flags_known_ = flags != nullptr;
        fireplace_ = flags && (flags[1] & 4);
        day_period_ = flags && (flags[0] & 4);
        timer_flags_ = flags ? flags[3] : 0;
        // An interruption or changed status invalidates the previous pairing.
        if (!status_seen_ || now-status_time_ > MAX_AGE_MS ||
            std::memcmp(bytes, status_, sizeof(status_)) != 0) {
            paired_ = false;
            heater_pair_ = false;
        }
        std::memcpy(status_, bytes, sizeof(status_));
        status_time_ = now;
        status_seen_ = true;
        check_heater_pair(now);
    }

    void outputs(uint16_t word, uint32_t now) {
        // The observed EX50 output word has high byte 30/31 and six low
        // flags. Retain the physical bit positions for diagnostic display.
        const bool valid = (word & 0xfec0) == 0x3000;
        if (!valid || !outputs_seen_ || (word & 0x1e) != heater_stage_mask_ ||
            bool(word & 0x20) != heater_water_) heater_pair_ = false;
        outputs_seen_ = valid;
        output_time_ = now;
        heater_stage_mask_ = word & 0x1e;
        heater_water_ = word & 0x20;
        compressor_output_ = word & 0x01;
        check_heater_pair(now);
    }

    // The tested EX50 has the 6 kW heater. No estimate for unseen patterns.
    static int ex50_stage_watts(byte mask) {
        if ((mask & ~0x1e) || (mask >= 0x10 && mask < 0x16)) return -1;
        return (mask & 0x0e) * 250 + ((mask & 0x10) ? 2500 : 0);
    }

    // Bank 00 settings can span multiple separate replies. A changed value
    // revokes the current power sample's circuit evidence immediately.
    void circuit_setting(uint16_t address, uint16_t value, uint32_t now) {
        switch (address) {
            case 0x33a: heating_setting_.set(value == HEATING_COMMAND, now); break;
            case 0x33c: idle_setting_.set(value == 300, now); break;
            case 0x3e8: water_setting_.set(value == WATER_COMMAND, now); break;
            default: return;
        }
        if (!settings_ready(now)) circuit_sample_ = false;
    }

    void power(uint16_t frequency, uint16_t output, uint16_t additional,
               uint16_t total, uint16_t input, uint32_t now, uint16_t command = NO_COMMAND,
               uint16_t run_timer = NO_COMMAND, uint16_t defrost_timer = NO_COMMAND,
               uint16_t threshold = NO_COMMAND) {
        run_timer_ = run_timer;
        defrost_timer_ = defrost_timer;
        threshold_ = threshold;
        if (additional != additional_) heater_pair_ = false;
        command_ = command;
        circuit_sample_ = command != NO_COMMAND && settings_ready(now);
        frequency_ = frequency; output_ = output; additional_ = additional;
        total_ = total; input_ = input;
        power_time_ = now;
        power_seen_ = true;
        check_heater_pair(now);
        // A later power-only reply must not discard an already confirmed
        // pairing while the observed status is unchanged and still fresh.
        // status() clears the pairing on change or an expired status gap.
        paired_ = status_seen_ && now-status_time_ <= MAX_AGE_MS &&
                  (paired_ || now-status_time_ <= PAIR_WINDOW_MS);
    }

    // alarm_code is the type of the newest journal event if it is an
    // alarm raise, otherwise zero. Negative means no fresh confirmed log.
    Result result(uint32_t now, int alarm_code = -1, bool use_circuit = false) const {
        auto r = classify(now, alarm_code);
        if (!power_seen_ || now-power_time_ > MAX_AGE_MS) return r;
        defrost_diagnostics(r, now);
        if (command_ <= 1000) r.circuit_command = command_;
        if (std::isfinite(r.heating_input))
            r.allocation = input_ == 0 ? Allocation::STOPPED : Allocation::PROFILE;
        // heater_only_known also requires a consistent sum and either a
        // fully stopped compressor or positive frequency, input and output.
        if (!use_circuit || !r.heater_only_known) return r;
        if (input_ == 0) {
            r.heating_input = r.water_input = 0;
            r.allocation = Allocation::STOPPED;
            return r;
        }
        if (!circuit_sample_ || !settings_ready(now)) return r;
        const bool water = command_ == WATER_COMMAND;
        const bool output_paired = r.stage_mask_known &&
            (power_time_ - output_time_ <= PAIR_WINDOW_MS ||
             output_time_ - power_time_ <= PAIR_WINDOW_MS);
        if ((!water && command_ != HEATING_COMMAND) ||
            (r.production_known && (r.mode == CZMD_HOT_WATER) != water) ||
            (output_paired && r.water_output != water)) {
            // Do not guess during a transition or expose a contradictory COP.
            r.heating_input = r.water_input = r.heating_cop = r.water_cop = NAN;
            r.allocation = Allocation::CONFLICT;
            return r;
        }
        // Attribute compressor watts only. Preserve the stricter requirements
        // for COP, mode, actual production flags and the separate heater.
        r.heating_input = water ? 0 : input_;
        r.water_input = water ? input_ : 0;
        r.allocation = Allocation::CIRCUIT;
        return r;
    }

private:
    static constexpr uint16_t HEATING_COMMAND = 1000, WATER_COMMAND = 550;
    struct Setting {
        uint32_t updated = 0;
        bool matches = false;
        void set(bool match, uint32_t now) { matches = match; updated = now; }
        bool fresh(uint32_t now) const { return matches && now-updated <= SETTINGS_MAX_AGE_MS; }
    };
    bool settings_ready(uint32_t now) const {
        return heating_setting_.fresh(now) && idle_setting_.fresh(now) && water_setting_.fresh(now);
    }
    void defrost_diagnostics(Result &r, uint32_t now) const {
        if (!r.defrost_known || !paired_ || !r.heater_only_known) return;
        const bool stopped = frequency_ == 0;
        if (r.defrost && !stopped) return;
        r.defrost_heater_w = r.defrost ? additional_ : 0;
        r.defrost_phase = r.defrost ? DefrostPhase::DEFROST : DefrostPhase::INACTIVE;
        // The 3x transition precedes the 1x/16 interval. A zero run timer
        // alone cannot distinguish a defrost from another compressor stop.
        if (!r.defrost && !stopped && run_timer_ == 0 &&
            (status_[1] == 0x3a || status_[1] == 0x3c || status_[1] == 0x3e) &&
            defrost_timer_ >= 118 && defrost_timer_ <= 127)
            r.defrost_phase = DefrostPhase::RAMP_DOWN;

        if (room_ <= 0 || room_ > 500 || exhaust_ < -500 || exhaust_ > 500) return;
        const int expected = 2 * room_ / 5;
        // 999 is a sentinel when the exhaust is at or below freezing.
        // Estimate only inside the observed range of indoor temperatures.
        if (threshold_ == 999) {
            if (exhaust_ <= 0 && room_ >= 236 && room_ <= 252)
                r.defrost_threshold = expected / 10.0f;
            return;
        }
        if (threshold_ == 0 || std::abs(int(threshold_) - expected) > 1) return;
        r.defrost_threshold = threshold_ / 10.0f;
        // The timer can remain near 120 for minutes before it starts.
        // Require headroom below the temperature-dependent initial value.
        if (!r.defrost || exhaust_ < threshold_ || defrost_timer_ == 0 ||
            defrost_timer_ > 110 || defrost_timer_ + 2 >= 30000 / room_) return;
        const uint32_t elapsed = (now - power_time_) / 1000;
        if (elapsed >= defrost_timer_) return;
        r.defrost_remaining = defrost_timer_ - elapsed;
        r.defrost_phase = DefrostPhase::COUNTDOWN;
    }

    Result classify(uint32_t now, int alarm_code) const {
        Result r;
        r.stage_mask_known = outputs_seen_ && now-output_time_ <= MAX_AGE_MS;
        if (r.stage_mask_known) {
            r.heater_stage_mask = heater_stage_mask_;
            r.water_output = heater_water_;
            r.compressor_output = compressor_output_;
        }
        r.status_known = status_seen_ && now-status_time_ <= MAX_AGE_MS;
        if (r.status_known) {
            std::memcpy(r.raw_status, status_, sizeof(status_));
            // EX50 defrost cycle. The 3x ramp-down profile still
            // produces heat and is distinct from the 1x/16 interval.
            const bool known_group = status_[0] == 0x20 || status_[0] == 0x23 ||
                status_[0] == 0x28 || status_[0] == 0x2b || status_[0] == 0x30 || status_[0] == 0x38;
            if (known_group && !status_[2] && !status_[3]) {
                // Only 18/1A/1C/1E with trailer 16 were seen in defrost.
                r.defrost = status_[4] == 0x16 && (status_[1] & 0xf9) == 0x18;
                r.defrost_known = r.defrost || (status_[4] == 0x10 && non_defrost(status_[1]));
                // Requests can coexist or persist while the compressor is
                // stopped. They do not determine energy allocation.
                r.demand_known = r.defrost_known;
                r.heating_demand = status_[1] & 2;
                r.water_demand = status_[1] & 4;
                // Equivalent to a positive 02d7 in all paired EX50 samples,
                // even during defrost. Do not equate this with output.
                r.water_compressor_request = (status_[0] & 8) && (status_[1] & 0x0c) == 0x0c;
                r.cold_weather = status_[0] & 0x10;
                r.day_period_known = flags_known_;
                r.day_period = day_period_;
                // 0016:20 mirrors the 0017:01 boost bit. The additional
                // 80 flag lasted only the first ten minutes of weekly boost.
                r.scheduled_start_known = flags_known_ && !(timer_flags_ & ~0xa0) &&
                    bool(timer_flags_ & 0x20) == bool(status_[0] & 1) && timer_flags_ != 0x80;
                r.scheduled_start = r.scheduled_start_known && timer_flags_ == 0xa0;
            }
        }
        if (!power_seen_ || now-power_time_ > MAX_AGE_MS) return r;
        // Compressor input remains useful when its destination is unknown.
        // This excludes the separately reported electric heater.
        // Like the allocation, it must expire when complete power replies stop.
        if (input_ <= 32767) r.input_power = input_;
        // Heater-only operation also occurs in normal defrost and water
        // cycles. All five measurements must agree in a single reply.
        const bool stopped = frequency_ == 0 && input_ == 0 && output_ == 0;
        const bool running = frequency_ > 0 && frequency_ <= 32767 &&
            input_ > 0 && input_ <= 32767 && output_ > 0 && output_ <= 32767;
        if ((running || stopped) && total_ <= 32767 &&
            static_cast<uint32_t>(output_) + additional_ == total_) {
            r.heater_only_known = true;
            r.heater_only = stopped && additional_ > 0;
            // The EX50 hot-water energy counter follows output bit 0x20.
            // During a transition wait for stage, demand and power to agree.
            if (additional_ == 0 && (!r.stage_mask_known || !heater_stage_mask_)) {
                r.heater_destination = CZMD_IDLE;
            } else if (additional_ > 0 && r.stage_mask_known && r.demand_known &&
                       heater_pair_ && now-heater_pair_time_ <= MAX_AGE_MS &&
                       ex50_stage_watts(heater_stage_mask_) == additional_ &&
                       heater_water_ == r.water_demand && (r.water_demand || r.heating_demand)) {
                r.heater_destination = heater_water_ ? CZMD_HOT_WATER : CZMD_ROOM_HEATING;
            }
            if (stopped) r.activity = CZCMP_STOPPED;
            if (r.status_known && flags_known_ && alarm_code >= 0) {
                const bool stop_profile = ((status_[0] == 0x28 && (status_[1] == 0x02 || status_[1] == 0x06)) ||
                                           (status_[0] == 0x38 && status_[1] == 0x02)) &&
                    !status_[2] && !status_[3] && status_[4] == 0x10;
                // A changed stop profile must acquire its own power sample.
                const bool suspect = stop_profile && !fireplace_ &&
                    (alarm_code == 0x01 || alarm_code == 0x02);
                r.alarm_stop_known = !suspect || paired_;
                r.alarm_stop = suspect && paired_ && stopped;
            }
        }
        // A complete zero-power snapshot proves zero allocation even during defrost.
        if (stopped && additional_ == 0 && total_ == 0) {
            r.activity = CZCMP_STOPPED;
            r.production_known = true;
            r.heating_input = r.water_input = 0;
            if (status_seen_ && now-status_time_ <= MAX_AGE_MS && profile_mode() == CZMD_IDLE)
                r.mode = CZMD_IDLE;
            return r;
        }
        if (!paired_ || now-status_time_ > MAX_AGE_MS) return r;
        r.mode = profile_mode();
        if (r.mode != CZMD_ROOM_HEATING && r.mode != CZMD_HOT_WATER) {
            r.mode = CZMD_UNKNOWN;
            return r;
        }
        // Contradictory/invalid snapshots do not establish active production.
        if (frequency_ == 0 || frequency_ > 32767 || output_ == 0 || output_ > 32767 ||
            input_ == 0 || input_ > 32767 || total_ > 32767 || additional_ > 32767) {
            r.mode = CZMD_UNKNOWN;
            return r;
        }
        r.activity = CZCMP_RUNNING;
        r.production_known = true;
        // All panel comparisons used zero additional power. Do not assume
        // where the electric heater delivers its heat when it becomes active.
        if (additional_ != 0 || total_ != output_) return r;
        const float cop = static_cast<float>(output_) / input_;
        if (r.mode == CZMD_ROOM_HEATING) {
            r.heating_input = input_; r.water_input = 0; r.heating_cop = cop;
        } else {
            r.water_input = input_; r.heating_input = 0; r.water_cop = cop;
        }
        return r;
    }

    // Accept any arrival order. Only a fresh triplet renews this estimate.
    // The usual seven-second poll does not flicker to unknown on each reply.
    void check_heater_pair(uint32_t now) {
        if (outputs_seen_ && status_seen_ && power_seen_ &&
            now-output_time_ <= PAIR_WINDOW_MS && now-status_time_ <= PAIR_WINDOW_MS &&
            now-power_time_ <= PAIR_WINDOW_MS) {
            heater_pair_ = true;
            heater_pair_time_ = now;
        }
    }

    static bool non_defrost(byte value) {
        switch (value) {
            case 0x02: case 0x06: case 0x08: case 0x0a: case 0x0c: case 0x0e:
            case 0x28: case 0x2a: case 0x2c: case 0x2e: case 0x3a: case 0x3c:
            case 0x3e: case 0xa8: case 0xaa: case 0xae: case 0xba: case 0xbe:
                return true;
            default: return false;
        }
    }

    COMFORTZONE_MODE profile_mode() const {
        // Observed 01:0017..001b profiles only. 2E is panel-confirmed water,
        // including after boost is switched off; it is not a 50/50 heat split.
        // 2C is supported by the older decoder and zero heating request in
        // captured water cycles. Defrost has its own flag and no heat allocation.
        // Passive EX50 capture 2026-10-26/27: 1723 fresh 20/2A pairs have
        // positive heating-request frequency at 02D5, zero water request at
        // 02D7 and positive actual frequency/input/output. 20/08 pairs are
        // all zero. First-byte bit 08 participates in water requests.
        // It cannot on its own establish compressor activity.
        if (status_[2] != 0 || status_[3] != 0 || status_[4] != 0x10) return CZMD_UNKNOWN;
        // Cold-weather EX50 observations: 38/2A had positive heating requests
        // only; 38/2E coincided with increases in the tank energy counter.
        if (status_[0] == 0x38) {
            if (status_[1] == 0x2a) return CZMD_ROOM_HEATING;
            if (status_[1] == 0x2e) return CZMD_HOT_WATER;
            return CZMD_UNKNOWN;
        }
        if (status_[0] == 0x20 && status_[1] != 0x08 && status_[1] != 0x2a)
            return CZMD_UNKNOWN;
        // Week capture: 23/2A and 30/2A heating; 23/2E water.
        // Do not assign a generic meaning to first-byte bits or stop profiles.
        if (status_[0] == 0x30 && status_[1] != 0x2a) return CZMD_UNKNOWN;
        if (status_[0] == 0x23 && status_[1] != 0x08 && status_[1] != 0x2a && status_[1] != 0x2e)
            return CZMD_UNKNOWN;
        if (status_[0] != 0x23 && status_[0] != 0x30 && status_[0] != 0x20 && status_[0] != 0x28 && status_[0] != 0x2b) return CZMD_UNKNOWN;
        switch (status_[1]) {
            case 0x08: return CZMD_IDLE;
            case 0x2a: return CZMD_ROOM_HEATING;
            case 0x2c: case 0x2e: return CZMD_HOT_WATER;
            default: return CZMD_UNKNOWN;
        }
    }

    byte status_[5]{};
    Setting heating_setting_, idle_setting_, water_setting_;
    uint16_t command_ = NO_COMMAND;
    int16_t room_ = 0, exhaust_ = 0;
    uint16_t run_timer_ = NO_COMMAND, defrost_timer_ = NO_COMMAND, threshold_ = NO_COMMAND;
    bool circuit_sample_ = false;
    uint16_t frequency_{}, output_{}, additional_{}, total_{}, input_{};
    uint32_t status_time_{}, power_time_{};
    bool status_seen_ = false, power_seen_ = false, paired_ = false;
    uint32_t output_time_{};
    uint32_t heater_pair_time_{};
    bool heater_water_ = false, heater_pair_ = false, compressor_output_ = false;
    byte heater_stage_mask_{}, timer_flags_{};
    bool flags_known_ = false, fireplace_ = false, day_period_ = false, outputs_seen_ = false;
};
