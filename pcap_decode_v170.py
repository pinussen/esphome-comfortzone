#!/usr/bin/env python3
"""Offline protocol-170 analysis: byte ranges, overlaps and dated records.

No device access or writes. Only complete CRC-valid replies enter the memory
map. Every capture is analysed separately; addresses from other protocols,
devices and memory banks are never merged. JSON includes provenance and age.
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
from dataclasses import dataclass
from datetime import datetime
import json
from pathlib import Path
import statistics
import struct

from subcounters_v170 import circulation_raw, startup_sample, subcounters

REGISTER_SCHEMA = json.loads((Path(__file__).resolve().parent /
    'components/comfortzone/third_party/comfortzone_heatpump/registers_v170.json').read_text())
PREFIX = bytes.fromhex(REGISTER_SCHEMA['prefix'])
REGISTER_TYPES = {'u8': (1, False), 'u16': (2, False), 'i16': (2, True), 'u32': (4, False)}


def _crc_byte(value):
    for _ in range(8):
        value = (value >> 1) ^ (0x8c if value & 1 else 0)
    return value


_CRC_TABLE = bytes(map(_crc_byte, range(256)))


def crc8(data):
    crc = 0
    for b in data:
        crc = _CRC_TABLE[crc ^ b]
    return crc


def packets(path):
    """Classic PCAP Ethernet/IPv4 UDP, both byte orders and time resolutions."""
    with Path(path).open('rb') as f:
        h = f.read(24)
        formats = {b'\xd4\xc3\xb2\xa1': ('<', 1e6),
                   b'\xa1\xb2\xc3\xd4': ('>', 1e6),
                   b'\x4d\x3c\xb2\xa1': ('<', 1e9),
                   b'\xa1\xb2\x3c\x4d': ('>', 1e9)}
        if len(h) != 24 or h[:4] not in formats:
            raise ValueError('Expected classic PCAP')
        order, scale = formats[h[:4]]
        if struct.unpack_from(order+'I', h, 20)[0] != 1:
            raise ValueError('Expected Ethernet link type')
        while h := f.read(16):
            if len(h) != 16:
                raise ValueError('Truncated packet header')
            sec, sub, length, _ = struct.unpack(order+'IIII', h)
            p = f.read(length)
            if len(p) != length:
                raise ValueError('Truncated packet')
            if len(p) < 42 or p[12:14] != b'\x08\x00' or p[14] >> 4 != 4 or p[23] != 17:
                continue
            ihl = (p[14] & 15)*4
            total = int.from_bytes(p[16:18], 'big')
            if ihl < 20 or total < ihl+8 or len(p) < 14+total:
                continue
            if int.from_bytes(p[20:22], 'big') & 0x3fff:  # fragmented IP
                continue
            off = 14+ihl
            size = int.from_bytes(p[off+4:off+6], 'big')
            if size < 8 or size > total-ihl:
                continue
            yield sec+sub/scale, p[off+8:off+size]


@dataclass(frozen=True)
class Frame:
    time: float
    raw: bytes

    @property
    def address(self):
        return int.from_bytes(self.raw[19:21], 'little')

    @property
    def data(self):
        return self.raw[21:-1]

    @property
    def bank(self):
        return self.raw[18]

    @property
    def reg(self):
        return self.raw[18:21].hex(' ')

    @property
    def device(self):
        return self.raw[6:10].hex()

    def read(self, address, size):
        off = address-self.address
        if 0 <= off and off+size <= len(self.data):
            return self.data[off:off+size]
        return None


def valid_frame(p):
    return (len(p) >= 22 and p[10] == len(p) and p[11] in b'RrWw'
            and crc8(p[:4]) == p[4]
            and crc8(bytes(b ^ 255 for b in p[:4])) == p[5]
            and crc8(p[:-1]) == p[-1])


def heater_stages(word):
    """Return the raw stage mask and optional wattage for the observed 6 kW EX50."""
    if word & 0xfec0 != 0x3000:
        return None, None
    mask = word & 0x1e
    watts = (mask & 14) * 250 + (2500 if mask & 16 else 0)
    return mask, None if 0x10 <= mask < 0x16 else watts


def decode_flags(f):
    """EX50 status for a single validated bank 1 reply. Requests can overlap."""
    result = {}
    if (b := f.read(0x145, 2)) is not None:
        word = int.from_bytes(b, 'little')
        mask, watts = heater_stages(word)
        if mask is not None:
            result.update(heater_stage_mask=mask, ex50_heater_stage_w=watts)
            result['candidate_water_output'] = bool(word & 0x20)
            result['compressor_output'] = bool(word & 0x01)
            result['output_bit_0100'] = bool(word & 0x100)
            result['candidate_compressor_prestart'] = (word & 0x101) == 0x100
    if (b := f.read(0x13, 2)) is not None:
        result['fireplace_mode'] = bool(b[1] & 4)
    status = f.read(0x17, 5)
    if not status:
        return result
    result['raw_status'] = status.hex()
    group, mode, a, b, tail = status
    if group not in (0x20, 0x23, 0x28, 0x2b, 0x30, 0x38) or a or b:
        return result
    if flags := f.read(0x13, 4):
        result['day_period'] = bool(flags[0] & 4)
        if flags[3] in (0, 0x20, 0xa0) and bool(flags[3] & 0x20) == bool(group & 1):
            result['scheduled_boost_start'] = flags[3] == 0xa0
    defrost = tail == 0x16 and (mode & 0xf9) == 0x18
    other = tail == 0x10 and mode in (
        0x02, 0x06, 0x08, 0x0a, 0x0c, 0x0e, 0x28, 0x2a, 0x2c, 0x2e,
        0x3a, 0x3c, 0x3e, 0xa8, 0xaa, 0xae, 0xba, 0xbe)
    if defrost or other:
        result.update(defrost=defrost, heating_demand=bool(mode & 2),
                      water_demand=bool(mode & 4), cold_weather=bool(group & 0x10),
                      water_compressor_request=bool(group & 8) and mode & 0x0c == 0x0c)
    return result


def candidate_schedule(f):
    """Only whole four-byte records, aligned to observed EX50 bank 3 slots."""
    slots = []
    for address in range(0xf1e, 0xf32, 4):
        if record := f.read(address, 4):
            day, hour, minute, action = record
            if day in (1, 2, 3, 4, 5, 6, 7, 9, 10) and hour < 24 and minute < 60 and action in (6, 7, 8):
                slots.append({'address': f'{address:04x}', 'day_code': day,
                              'time': f'{hour:02d}:{minute:02d}', 'action_code': action})
    return slots


def decode_fields(f):
    """Schema read mappings plus explicitly marked experimental candidates."""
    result = {}
    if f.raw[11:12] != b'r' or f.raw[12:18] != PREFIX or f.address + len(f.data) > 65536:
        return result
    for field in REGISTER_SCHEMA['fields']:
        if field['bank'] != f.bank:
            continue
        size, signed = REGISTER_TYPES[field['type']]
        if (b := f.read(int(field['address'], 16), size)) is None:
            continue
        value = int.from_bytes(b, 'little', signed=signed)
        if 'raw_bounds' in field and not field['raw_bounds'][0] <= value <= field['raw_bounds'][1]:
            continue
        result[field['offline_name']] = (None if value in field.get('invalid_raw', []) else
            value if field.get('offline_raw', False) else value / field['divisor'])
    if f.bank == 0:
        if (b := f.read(0x0e, 2)) is not None:
            # Retain the old keys. The EX50 panel test confirmed the low
            # two bits. Other flags in this word may change independently.
            code = int.from_bytes(b, 'little')
            result['candidate_hot_water_priority_code'] = f'{code:04x}'
            result['candidate_hot_water_priority'] = {1: 'low', 2: 'normal', 3: 'high'}.get(code & 3)
    if f.bank == 1:
        result.update(decode_flags(f))
        if (duty := circulation_raw(f)) is not None:
            result['candidate_circulation_command_pct'] = duty / 10
        if startup := startup_sample(f):
            result['candidate_startup'] = startup._asdict()
        if sample := subcounters(f):
            result['subcounters'] = sample._asdict()
        if (b := f.read(0x47b, 4)) is not None:
            result['candidate_version_bytes'] = b.hex(' ')
        if 'target_flow_c' in result and 'flow_room_correction_k' in result:
            result['flow_before_room_correction_c'] = round(
                result['target_flow_c'] - result['flow_room_correction_k'], 1)
        if (b := f.read(0x2e9, 0x323 - 0x2e9)) is not None:
            frequency, output, additional, total, power_in = (
                struct.unpack_from('<H', b, a - 0x2e9)[0]
                for a in (0x2e9, 0x313, 0x315, 0x319, 0x321))
            off = frequency == power_in == output == 0
            running = all(0 < x <= 32767 for x in (frequency, output, power_in))
            if (off or running) and output + additional == total <= 32767:
                result['electric_heater_only'] = off and additional > 0
        if (b := f.read(4, 6)) is not None:
            hour, minute, second, day, month, year = b
            try:
                result['pump_datetime'] = datetime(2000+year, month, day, hour, minute, second).isoformat()
                if (weekday := f.read(10, 1)) is not None:
                    result['weekday_raw'] = weekday[0]
            except ValueError:
                result['invalid_clock_hex'] = b.hex()
        # 12 float32 values repeated in two neighbouring arrays. Sensor names
        # remain candidates: close numerical agreement does not prove semantics.
        for addr in (0xe1, 0x111):
            if (b := f.read(addr, 48)) is not None:
                vals = struct.unpack('<12f', b)
                result[f'candidate_float_temperatures_{addr:04x}'] = [
                    round(v/10, 5) if abs(v) < 1e6 else None for v in vals]
    if f.bank == 3 and (slots := candidate_schedule(f)):
        result['candidate_schedule'] = slots
    return result


def event_snapshot(latest, f, max_age=2):
    """Return one complete EX50 journal read. Firmware requires two matching reads."""
    if f.bank != 3 or f.address != 0xe79:
        return None
    addresses = (0xd15, 0xdc7, 0xe79)
    parts = [latest.get((f.device, 3, a)) for a in addresses]
    if any(p is None or p.device != f.device or p.bank != 3 or p.address != a or
           p.raw[:4] != f.raw[:4] or p.raw[11:18] != b'r' + PREFIX or not valid_frame(p.raw)
           for p, a in zip(parts, addresses)):
        return None
    if parts[-1] != f or not parts[0].time <= parts[1].time <= f.time <= parts[0].time + max_age:
        return None
    if tuple(len(p.data) for p in parts) not in ((178, 178, 66), (178, 178, 178)):
        return None
    # The third address is read both as a 66-byte and a 178-byte block.
    data = b''.join(p.data[:size] for p, size in zip(parts, (178, 178, 66)))
    cursor = data[0]
    if cursor >= 30:
        return None
    rows = []  # physical slots, preserving compatibility with previous reports
    for slot in range(30):
        b = data[1+14*slot:15+14*slot]
        if b in (bytes(14), b'\xff' * 14):
            continue
        if len(rows) != slot:  # no gaps in a partially populated ring
            return None
        day, month, year, hour, minute, second = b[:6]
        try:
            when = datetime(2000+year, month, day, hour, minute, second).isoformat()
        except ValueError:
            return None
        row = {'slot': slot, 'datetime': when, 'state_raw': b[6],
               'code_raw': b[7], 'extra_hex': b[8:].hex(), 'raw_hex': b.hex()}
        if b[6] == 1:
            row['alarm'] = {1: 'High gas pressure', 2: 'Inverter alarm', 0x12: 'Filter change (probable)'}.get(
                b[7], f'Unknown (0x{b[7]:02X})')
        rows.append(row)
    if not rows or (len(rows) < 30 and len(rows) != cursor):
        return None
    newest_first = (rows[cursor:] + rows[:cursor])[::-1]
    return {'device': f.device, 'capture_time': f.time, 'header_raw': cursor,
            'trailer_raw': data[-1], 'source_times': [p.time for p in parts],
            'interpretation': 'Pump local time. Slot order follows the next-write index. History alone cannot establish an active fault.',
            'newest_first_slots': [r['slot'] for r in newest_first],
            'latest_event': newest_first[0],
            'last_alarm': next((r for r in newest_first if 'alarm' in r), None),
            'records': rows}


def analyze(path):
    counts = Counter()
    byreg = defaultdict(list)
    latest = {}
    journal = {}
    overlaps = defaultdict(Counter)
    fields = []
    events = {}
    previous = None
    times = []
    for t, p in packets(path):
        counts['udp_payloads'] += 1
        if not valid_frame(p):
            counts['invalid_or_non_frame'] += 1
            continue
        counts['valid_frames'] += 1
        if previous and p == previous.raw and 0 <= t-previous.time < .1:
            counts['consecutive_identical_within_100ms'] += 1
        previous = Frame(t, p)
        if p[12:18] != PREFIX:
            counts['other_protocol_frames'] += 1
            continue
        counts[chr(p[11])] += 1
        if p[11] != ord('r'):
            continue
        f = Frame(t, p)
        times.append(t)
        byreg[(f.device, f.reg)].append(f)
        for (device, bank, addr), other in latest.items():
            if device != f.device or bank != f.bank or addr == f.address or not 0 <= t-other.time <= 10:
                continue
            start = max(addr, f.address)
            end = min(addr+len(other.data), f.address+len(f.data))
            if end <= start:
                continue
            key = (f.device, f.bank, min(addr, f.address), max(addr, f.address), start, end)
            a, b = f.read(start, end-start), other.read(start, end-start)
            c = overlaps[key]
            c['comparisons'] += 1
            c['equal_bytes'] += sum(x == y for x, y in zip(a,b))
            c['compared_bytes'] += len(a)
            c['exact_matches'] += a == b
            c['nonzero_compared_bytes'] += sum(x != 0 or y != 0 for x,y in zip(a,b))
        latest[f.device, f.bank, f.address] = f
        if decoded := decode_fields(f):
            fields.append({'capture_time': t, 'device': f.device, 'register': f.reg, **decoded})
        if f.bank != 3 or f.address not in (0xd15, 0xdc7, 0xe79):
            continue
        if f.address == 0xd15:
            journal[f.device] = {}
        pending = journal.get(f.device)
        if pending is None:
            continue
        if (f.device, 3, f.address) in pending:
            journal.pop(f.device)
            continue
        pending[f.device, 3, f.address] = f
        if f.address != 0xe79:
            continue
        if snapshot := event_snapshot(journal.pop(f.device), f):
            fingerprint = (f.device, f.raw[:4], snapshot['header_raw'], snapshot['trailer_raw'],
                           tuple(r['raw_hex'] for r in snapshot['records']))
            snapshot['complete_reads'] = events.get(fingerprint, {}).get('complete_reads', 0) + 1
            events[fingerprint] = snapshot
    regs = []
    for (device, reg), frames in sorted(byreg.items()):
        intervals = [b.time-a.time for a,b in zip(frames,frames[1:]) if b.time-a.time > .1]
        regs.append({'device': device, 'register': reg, 'count': len(frames),
                     'data_lengths': sorted({len(f.data) for f in frames}),
                     'distinct_payloads': len({f.data for f in frames}),
                     'median_interval_seconds': round(statistics.median(intervals),3) if intervals else None,
                     'data_bytes': sum(len(f.data) for f in frames)})
    return {'capture': str(Path(path).resolve()), 'counts': dict(counts),
            'reply_duration_seconds': round(max(times)-min(times),3) if times else 0,
            'registers': regs,
            'overlaps': [{'device': d, 'bank': bank, 'bases': [hex(a),hex(b)],
                          'range_start': hex(s), 'range_end_exclusive': hex(e), **c}
                         for (d,bank,a,b,s,e),c in sorted(overlaps.items())],
            'decoded_fields': fields, 'event_snapshots': list(events.values()),
            'caveats': ['Identical payloads are not automatically retransmissions.',
                        'Event snapshots count complete reads. Firmware requires two matching reads within 180 seconds.',
                        '100ms metric detects rapid repeats, not their cause.',
                        'Overlap comparisons use replies at most 10 seconds apart, not atomic snapshots.',
                        'No memory-card presence information is inferred from traffic.']}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('pcap', type=Path, nargs='+')
    p.add_argument('--output', type=Path, required=True)
    a = p.parse_args()
    results = [analyze(path) for path in a.pcap]
    a.output.write_text(json.dumps(results, indent=2, ensure_ascii=False, allow_nan=False)+'\n')
    for r in results:
        print(r['capture'], r['counts'], 'registers=',len(r['registers']),
              'overlaps=',len(r['overlaps']), 'event_snapshots=',len(r['event_snapshots']))


if __name__ == '__main__':
    main()
