#!/usr/bin/env python3
"""Recheck EX50 observations on PCAPs, without connecting to a pump.

Each file and sender/recipient pair is independent. Counts refer to samples,
not elapsed time. Only compare complete fields from a single valid read, except
for explicitly paired measurements and the three-part event log.
"""
import argparse
from collections import Counter, deque
from datetime import datetime
import json
from pathlib import Path
import struct

from pcap_decode_v170 import Frame, PREFIX, decode_flags, event_snapshot, heater_stages, packets, valid_frame
from heater_evidence_v170 import HeaterEvidence


def curve5(temperature, points):
    """Observed part of curve 5. Raw tenths, truncation towards zero."""
    if tuple(points) != (258, 300, 347, 376, 410, 444) or not -50 <= temperature <= 200:
        return None
    i = 0 if temperature > 50 else 1 if temperature > 0 else 2
    return points[i] + int((100 - 50 * i - temperature) * (points[i + 1] - points[i]) / 50)


class Evidence:
    def __init__(self):
        self.counts = Counter()
        self.stages = Counter()
        self.heater = HeaterEvidence()
        self.recent = {'stage': deque(), 'status': deque()}
        self.pending = deque()
        self.last_time = self.previous_power = self.last_journal = None
        self.parts = {}

    def pop_power(self):
        t, additional, stopped, request = self.pending.popleft()
        heater_water = demand_water = None
        for key, records in self.recent.items():
            if not records:
                continue
            time, data = min(records, key=lambda x: abs(x[0] - t))
            if abs(time - t) >= 2:
                continue
            if key == 'stage':
                mask, watts = heater_stages(data)
                if watts is None:
                    self.counts['unknown_stage_pairs'] += 1
                    continue
                self.counts['stage_pairs'] += 1
                self.counts['stage_nonzero'] += additional > 0
                self.counts['stage_mismatch'] += additional != watts
                self.stages[f'0x{mask:02X}'] += 1
                if watts == additional and additional > 0:
                    heater_water = bool(data & 0x20)
            else:
                self.counts['status_pairs'] += 1
                demand_water = data.get('water_demand')
                if 'water_compressor_request' in data and request is not None:
                    self.counts['water_request_checks'] += 1
                    self.counts['water_request_positive'] += request
                    self.counts['water_request_mismatch'] += data['water_compressor_request'] != request
                    if data['water_demand'] and not int(data['raw_status'][:2], 16) & 8:
                        self.counts['water_without_bit08'] += 1
                        self.counts['water_without_bit08_with_heater'] += additional > 0
                if data.get('defrost'):
                    self.counts['defrost_pairs'] += 1
                    self.counts['defrost_compressor_nonzero'] += not stopped
                    self.counts['defrost_with_heater'] += additional > 0
        if heater_water is not None and demand_water is not None:
            self.counts['heater_destination_checks'] += 1
            self.counts['heater_destination_mismatch'] += heater_water != demand_water
            self.counts['heater_destination_water'] += heater_water

    def flush(self):
        self.heater.flush()
        while self.pending:
            self.pop_power()
        for queue in self.recent.values():
            queue.clear()
        self.previous_power = None
        self.parts.clear()

    def observe(self, f):
        c, t = self.counts, f.time
        if self.last_time is not None and t < self.last_time:
            c['backward_time'] += 1
            self.flush()
        self.last_time = t
        self.heater.observe(f)
        # A two-second look-ahead lets a closer following status win.
        while self.pending and t - self.pending[0][0] >= 2:
            self.pop_power()
        for queue in self.recent.values():
            while queue and t - queue[0][0] >= 4:
                queue.popleft()
        if f.bank == 3:
            self.journal(f)
            return
        if f.bank != 1:
            return
        if f.read(0x17, 5):
            flags = decode_flags(f)
            self.recent['status'].append((t, flags))
            c['status'] += 1
            c['scheduled_start_samples'] += bool(flags.get('scheduled_boost_start'))
            if (clock := f.read(4, 6)) and 'day_period' in flags:
                h, m, s, d, month, year = clock
                try:
                    day = datetime(2000 + year, month, d, h, m, s)
                except ValueError:
                    c['bad_clock'] += 1
                else:
                    c['day_schedule_checks'] += 1
                    start = 6 if day.weekday() >= 5 else 5
                    c['day_schedule_mismatch'] += flags['day_period'] != (start <= h < 19)
        if word := f.read(0x145, 2):
            self.recent['stage'].append((t, int.from_bytes(word, 'little')))
        if f.read(0x1f9, 0x21b - 0x1f9):
            correction, room, target = struct.unpack('<h4xh24xh', f.read(0x1f9, 34))
            c['room_checks'] += 1
            c['room_mismatch'] += correction != min(100, 2 * (target - room))
        if b := f.read(0x1e5, 22):
            x, *points, target, correction = struct.unpack('<8h4xh', b)
            estimate = curve5(x, points)
            if estimate is None:
                c['other_curve_or_range'] += 1
            else:
                c['curve_checks'] += 1
                c['curve_mismatch'] += target - correction != estimate
        if b := f.read(0x2cd, 6):
            high, low, ratio = struct.unpack('<3h', b)
            if high > 0 and low > 0:
                c['ratio_checks'] += 1
                c['ratio_mismatch'] += ratio != high * 10 // low
            else:
                c['invalid_pressures'] += 1
        if f.read(0x2e9, 0x323 - 0x2e9):
            freq, output, additional, total, power_in = (
                int.from_bytes(f.read(a, 2), 'little') for a in (0x2e9, 0x313, 0x315, 0x319, 0x321))
            if max(freq, output, additional, total, power_in) > 32767:
                c['invalid_power'] += 1
                self.previous_power = None
                return
            stopped = freq == output == power_in == 0
            c['power'] += 1
            c['total_mismatch'] += total != output + additional
            c['heater_only'] += stopped and total == additional and additional > 0
            request = None
            if b := f.read(0x2d7, 2):
                raw = int.from_bytes(b, 'little')
                if raw <= 2000:
                    request = raw > 0
            self.pending.append((t, additional, stopped, request))
            self.timers(f, freq)

    def timers(self, f, frequency):
        data = f.read(0x323, 6)
        if data is None:
            self.previous_power = None
            return
        off, start = struct.unpack('<H2xH', data)
        if self.previous_power:
            when, previous, wait = self.previous_power
            gap = f.time - when
            if 0 < gap < 10:
                if previous == 0 and frequency > 0:
                    self.counts['starts'] += 1
                    self.counts['early_starts'] += wait > gap + 1
                    self.counts['start_timer_near_900'] += 890 <= start <= 900
                if previous > 0 and frequency == 0:
                    self.counts['stops'] += 1
                    self.counts['stop_timer_near_300'] += 290 <= off <= 300
        self.previous_power = f.time, frequency, max(off, start)

    def journal(self, f):
        if f.address not in (0xd15, 0xdc7, 0xe79):
            return
        if f.address == 0xd15:
            self.parts.clear()
        key = (f.device, 3, f.address)
        if key in self.parts:
            self.parts.clear()
            return
        self.parts[key] = f
        if f.address == 0xe79:
            if snapshot := event_snapshot(self.parts, f):
                self.counts['journal_reads'] += 1
                self.last_journal = {k: snapshot[k] for k in ('header_raw', 'latest_event', 'last_alarm')}
            self.parts.clear()


def audit(stream):
    groups = {}
    for t, raw in stream:
        if raw[11:18] != b'r' + PREFIX or not valid_frame(raw):
            continue
        f = Frame(t, raw)
        if f.bank not in (1, 3, 5) or f.address + len(f.data) > 65536:
            continue
        key = (f.device, raw[:4].hex())
        if key not in groups:
            groups[key] = Evidence()
        groups[key].observe(f)
    reports = []
    for (device, recipient), data in sorted(groups.items()):
        data.flush()
        reports.append(dict(device=device, recipient=recipient, counts=dict(data.counts),
                            heater_evidence=dict(data.heater.totals),
                            heater_masks=dict(data.stages), journal=data.last_journal))
    return reports


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('paths', nargs='+', type=Path)
    args = parser.parse_args()
    print(json.dumps([{'file': str(path), 'streams': audit(packets(path))}
                      for path in args.paths], indent=2, sort_keys=True))
