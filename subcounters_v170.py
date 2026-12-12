"""Verify the EX50 heat and running-time remainders against independent replies.

Feed one ordered stream of checked reads per pump and destination. Bank 05
and bank 01 are sampled at different times. Combining them into a running
meter can introduce spurious reversals, so only check deltas here.
"""
from collections import Counter, deque
import struct
from typing import NamedTuple


QUANTUM = 36_000  # watt seconds per 0.01 kWh


class Subcounters(NamedTuple):
    compressor_heat_ws: int
    heater_heat_ws: int
    hot_water_heat_ws: int
    compressor_seconds: int
    total_seconds: int


class StartupSample(NamedTuple):
    """Observed ranges on this EX50. The position scale is still unknown."""
    position_raw: int
    hold_s: int
    ramp_s: int
    delay_s: int


def startup_sample(f):
    data = f.read(0x365, 8) if f.bank == 1 else None
    if not data:
        return None
    sample = StartupSample(*struct.unpack('<HBB3xB', data))
    if (sample.position_raw > 0x7fff or sample.hold_s > 10 or
            sample.ramp_s > 30 or sample.delay_s > 5):
        return None
    return sample


def circulation_raw(f):
    """Keep the live command separate from the configured heating speed."""
    data = f.read(0x2c9, 2) if f.bank == 1 else None
    if data:
        raw = int.from_bytes(data, 'little')
        if 300 <= raw <= 1000:
            return raw
    return None


def subcounters(f):
    """Keep the five readings synchronous. Do not splice long bank reads."""
    data = f.read(0x371, 12) if f.bank == 1 else None
    if not data:
        return None
    # 0375 and 0379 were zero. Their meaning is still unknown.
    sample = Subcounters(*struct.unpack('<HH2xH2xBB', data))
    if max(sample[:3]) >= QUANTUM or max(sample[3:]) >= 60:
        return None
    return sample


def closest(samples, when, window=2):
    if samples:
        t, value = min(samples, key=lambda pair: abs(pair[0] - when))
        if abs(t - when) < window:
            return value
    return None


class SubcounterEvidence:
    def __init__(self):
        self.totals = Counter()
        self.startup = Counter()
        self.reset()

    def reset(self):
        self.samples = deque()
        self.power = deque()
        self.water = deque()
        self.circulation = deque()
        self.output = deque()
        self.meters = deque()
        self.previous = None

    def flush(self):
        while self.samples:
            self.consume()
        self.reset()

    def observe(self, f):
        now = f.time
        while self.samples and now - self.samples[0][0] >= 2:
            self.consume()
        for records in (self.power, self.water, self.circulation, self.output, self.meters):
            while records and now - records[0][0] >= 4:
                records.popleft()
        if f.bank == 1 and f.read(0x2c9, 2):
            # Only these three distinct values were seen on this installation.
            raw = circulation_raw(f)
            route = raw == 550 if raw in (300, 550, 1000) else None
            self.circulation.append((now, route))
        if sample := subcounters(f):
            self.samples.append((now, sample, startup_sample(f)))
            self.totals['samples'] += 1
        elif f.bank == 5 and (data := f.read(0x2c, 20)):
            meters = struct.unpack('<5I', data)
            self.meters.append((now, None if 0xffffffff in meters else meters))

    def consume(self):
        t, sample, start = self.samples.popleft()
        power = closest(self.power, t)
        water = closest(self.water, t)
        route = closest(self.circulation, t)
        outputs = closest(self.output, t)
        meters = closest(self.meters, t)
        if start is not None:
            self.check_start(start, power, outputs)
        previous = self.previous
        self.previous = t, sample, power, water, outputs, meters, start, route
        if not previous:
            return
        when, prev, old_power, old_water, old_outputs, old_meters, old_start, old_route = previous
        ticks = (sample.total_seconds - prev.total_seconds) % 60
        if not 1 <= t - when < 20 or not ticks or abs(ticks - (t - when)) >= 1.5:
            self.totals['skipped_intervals'] += 1
            return
        self.totals['intervals'] += 1
        if old_meters and meters and all(a >= b for a, b in zip(meters, old_meters)):
            # The seconds and minutes can cross a minute boundary between reads.
            elapsed = (meters[4] - old_meters[4]) * 60 + sample.total_seconds - prev.total_seconds
            self.totals['minute_checks'] += 1
            self.totals['minute_mismatch'] += elapsed != ticks
            self.totals['minute_error_over_one'] += abs(elapsed - ticks) > 60
        comp, add, hw = ((a - b) % QUANTUM for a, b in zip(sample[:3], prev[:3]))
        running = (sample.compressor_seconds - prev.compressor_seconds) % 60
        if old_start is not None and start is not None:
            self.check_timers(old_start, start, ticks, running)
        output = old_output = None
        if outputs is not None and old_outputs is not None:
            output, old_output = bool(outputs & 0x20), bool(old_outputs & 0x20)
            if (outputs ^ old_outputs) & 1 == 0:
                self.totals['output_runtime_checks'] += 1
                self.totals['output_runtime_positive'] += outputs & 1
                self.totals['output_runtime_mismatch'] += running != (ticks if outputs & 1 else 0)
        # All three heat remainders come from the same reply. Equal endpoint
        # flags do not rule out a change and return during a gap. A shared
        # zero modulo 36 kJ cannot distinguish the two destinations.
        thermal = (comp + add) % QUANTUM
        if thermal or hw:
            for name, flag, prev_flag in [('output', output, old_output),
                                          ('circulation', route, old_route),
                                          ('demand', water, old_water)]:
                if flag is None or flag != prev_flag:
                    continue
                key = name + ('_water' if flag else '_heating')
                self.totals[key + '_checks'] += 1
                self.totals[key + '_mismatch'] += hw != (thermal if flag else 0)
        if not power or not old_power:
            return

        def verify(name, value, old_value, increment, modulus):
            if value != old_value:
                return
            self.totals[name + '_checks'] += 1
            self.totals[name + '_positive'] += value > 0
            success = increment == value * ticks % modulus
            self.totals[name + '_mismatch'] += not success
            self.totals[name + '_positive_mismatch'] += not success and value > 0

        verify('runtime', power[0], old_power[0], running, 60)
        verify('compressor', power[1], old_power[1], comp, QUANTUM)
        verify('heater', power[2], old_power[2], add, QUANTUM)
        if water and old_water:
            verify('water', sum(power[1:3]), sum(old_power[1:3]), hw, QUANTUM)
        # Discriminate delivered heat from electrical input on the same
        # samples. Exclude cases where the two hypotheses coincide.
        if power[1:] == old_power[1:] and (power[1] - power[3]) * ticks % QUANTUM:
            self.totals['heat_vs_input_checks'] += 1
            self.totals['heat_matches'] += comp == power[1] * ticks % QUANTUM
            self.totals['input_matches'] += comp == power[3] * ticks % QUANTUM

    def check_start(self, start, power, outputs):
        c = self.startup
        c['samples'] += 1
        if start.position_raw and start.delay_s:
            c['delay_active'] += 1
            c['delay_position_200'] += start.position_raw == 200
            if power is not None:
                c['delay_power_checks'] += 1
                c['delay_running'] += power[0]
        if outputs is not None and (outputs & 0x101) == 0x100:
            c['prestart_pairs'] += 1
            c['prestart_position_200'] += start.position_raw == 200
            if power is not None:
                c['prestart_power_checks'] += 1
                c['prestart_running'] += power[0]

    def check_timers(self, old, sample, ticks, running):
        # All values in each sample came from ONE reply, including the
        # clock and run seconds. Positive delay alone also occurs at idle.
        if not (old.position_raw and sample.position_raw):
            return
        c = self.startup
        if old.delay_s and not sample.delay_s:
            c['delay_exit_checks'] += 1
            c['delay_exit_mismatch'] += running != max(0, ticks - old.delay_s - 1)
        if not old.delay_s and old.ramp_s:
            c['ramp_checks'] += 1
            c['ramp_mismatch'] += sample.ramp_s != max(0, old.ramp_s - ticks)
        if old.hold_s > ticks:
            c['hold_checks'] += 1
            c['hold_position_changes'] += old.position_raw != sample.position_raw
            c['hold_timer_mismatch'] += sample.hold_s != old.hold_s - ticks
