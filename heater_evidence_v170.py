"""Verify EX50 output activation and heat destination candidates offline.

Feed one ordered stream of valid replies for a single endpoint pair. Keep
short windows instead of retaining a week's worth of frames. All energy
deltas remain in the pump's native units of 0.01 kWh of delivered heat.
"""
from collections import Counter, deque
import struct

from pcap_decode_v170 import decode_flags, heater_stages


# Invert only the level combinations seen on the 6 kW EX50. Lower wattages
# might have other encodings on other models. Keep independent bit counts.
POWER_MASKS = {heater_stages(0x3000 | mask)[1]: mask
               for mask in range(0, 32, 2) if heater_stages(0x3000 | mask)[1] is not None}


def bracket(series, start, end):
    """Require the same flag before, throughout and after a counter interval."""
    before = None
    for when, value in series:
        if when <= start:
            before = when, value
        elif before is None or value is None or before[1] != value:
            return None
        elif when >= end:
            if start - before[0] < 12 and when - end < 12:
                return value
            return None
    return None


class HeaterEvidence:
    def __init__(self):
        self.totals = Counter()
        self.reset()

    def reset(self):
        self.last_masks = {}
        self.edges = Counter()
        self.previous_counts = self.previous_energy = None
        self.output = deque()
        self.demand = deque()
        self.pending = deque()

    def edge(self, name, mask):
        last = self.last_masks.get(name)
        if last is not None and mask is not None:
            rising = mask & ~last
            for i in (1, 2, 3, 4):
                if rising & (1 << i):
                    self.edges[f'{name}_{i}'] += 1
        self.last_masks[name] = mask

    def counters(self, when, values):
        valid = 0xffffffff not in values
        if valid and self.previous_counts:
            start, previous = self.previous_counts
            delta = [v - p for v, p in zip(values, previous)]
            if 0 < when - start < 3600 and min(delta) >= 0:
                self.totals['counter_intervals'] += 1
                self.totals.update(self.edges)
                for i, increases in enumerate(delta, 1):
                    self.totals[f'counter_{i}'] += increases
                self.totals['unequal_intervals'] += any(
                    self.edges[f'combined_{i}'] != n for i, n in enumerate(delta, 1))
            else:
                self.totals['skipped_intervals'] += 1
        self.edges.clear()
        self.previous_counts = (when, values) if valid else None

    def interval(self, start, end, delta):
        out = bracket(self.output, start, end)
        if out is None or out != bracket(self.demand, start, end):
            return
        comp, heater, water = delta
        dest = 'water' if out else 'heating'
        self.totals[f'{dest}_intervals'] += 1
        self.totals[f'{dest}_compressor_heat'] += comp
        self.totals[f'{dest}_heater_heat'] += heater
        self.totals[f'{dest}_water_heat'] += water
        expected = comp + heater if out else 0
        self.totals[f'{dest}_error_over_1'] += abs(water - expected) > 1
        if heater and not comp:
            self.totals[f'{dest}_heater_only_increments'] += 1
            self.totals[f'{dest}_heater_only_heat'] += heater
            self.totals[f'{dest}_heater_only_water'] += water

    def flush(self):
        while self.pending:
            self.interval(*self.pending.popleft())
        self.reset()

    def observe(self, f):
        now = f.time
        while self.pending and now - self.pending[0][1] >= 12:
            self.interval(*self.pending.popleft())
        for series in (self.output, self.demand):
            while series and now - series[0][0] >= 44:
                series.popleft()
        if f.bank == 5:
            if data := f.read(0x10, 16):
                self.counters(now, struct.unpack('<4I', data))
            if data := f.read(0x2c, 12):
                energy = struct.unpack('<3I', data)
                if 0xffffffff in energy:
                    self.previous_energy = None
                    return
                if self.previous_energy:
                    start, previous = self.previous_energy
                    delta = tuple(v - p for v, p in zip(energy, previous))
                    if 0 < now - start < 20 and min(delta) >= 0:
                        self.pending.append((start, now, delta))
                self.previous_energy = now, energy
        elif f.bank == 1:
            if data := f.read(0x145, 2):
                word = int.from_bytes(data, 'little')
                mask, _ = heater_stages(word)
                self.output.append((now, bool(word & 32) if mask is not None else None))
                self.edge('direct', mask)
                self.edge('combined', mask)
            if data := f.read(0x315, 2):
                self.edge('combined', POWER_MASKS.get(int.from_bytes(data, 'little')))
            if f.read(0x17, 5):
                self.demand.append((now, decode_flags(f).get('water_demand')))
