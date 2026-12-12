"""Capture-backed checks for offline reconstruction, without live equipment."""
import json
import struct
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from pcap_decode_v170 import Frame, decode_fields, event_snapshot, valid_frame, crc8

FIXTURES = json.loads(Path(__file__).with_name('v170_capture_fixtures.json').read_text())['frames']


def frame(reg, time=100):
    return Frame(time, bytes.fromhex(FIXTURES[reg]))


class DecodeTest(unittest.TestCase):
    def test_priority_candidate_shared_address_across_versions(self):
        data = json.loads(Path(__file__).with_name('v170_priority_candidates.json').read_text())
        codes = []
        for sample in data['frames']:
            f = Frame(0, bytes.fromhex(sample['raw']))
            self.assertTrue(valid_frame(f.raw))
            code = int.from_bytes(f.read(0x0e, 2), 'little')
            codes.append(code)
            if sample['protocol'] == 170:
                self.assertEqual(decode_fields(f)['candidate_hot_water_priority'], 'normal')
            else:
                self.assertEqual(decode_fields(f), {}) # no cross-version decoding
        self.assertEqual(codes, [0x4152, 0x4152, 0x4153])

    def test_scalar_schema_signed_bounds_and_partial_fields(self):
        def sample(bank, address, payload, prefix=8):
            raw = bytearray(frame('010000').raw[:21])
            raw[10] = 22 + len(payload)
            raw[17] = prefix
            raw[18] = bank
            raw[19:21] = address.to_bytes(2, 'little')
            raw.extend(payload)
            raw.append(crc8(raw))
            self.assertTrue(valid_frame(raw))
            return decode_fields(Frame(0, bytes(raw)))
        self.assertEqual(sample(1, 0x32, b'\x85\xff')['te0_c'], -12.3)
        self.assertIsNone(sample(1, 0x32, b'\x22\xfc')['te0_c'])
        self.assertEqual(sample(0, 0x3ec, b'\x85\xff')['extra_hot_water_target_c'], -12.3)
        self.assertEqual(sample(0, 0x2a5, b'\x0b'), {})
        self.assertEqual(sample(0, 0x373, b'\xe9\x03'), {})
        self.assertEqual(sample(5, 0x2c, b'\x01\x02\x03'), {})
        self.assertEqual(sample(5, 0x2f, b'\x04'), {})
        self.assertEqual(sample(1, 0x32, b'\x85\xff', prefix=9), {})
        self.assertEqual(sample(1, 0xffff, b'\x00\x00'), {})
        self.assertEqual(sample(1, 0x1f3, struct.pack('<h4xh', 434, 86)),
                         {'target_flow_c': 43.4, 'flow_room_correction_k': 8.6,
                          'flow_before_room_correction_c': 34.8})
        self.assertEqual(sample(1, 0x1f3, struct.pack('<h4xh', 347, -4))
                         ['flow_before_room_correction_c'], 35.1)
        self.assertNotIn('flow_before_room_correction_c', sample(1, 0x1f9, b'\x04\x00'))
        self.assertNotIn('flow_before_room_correction_c', sample(1, 0x1f3, struct.pack('<h4xh', 347, -990)))
        self.assertEqual(sample(1, 0x2b4, struct.pack('<h2xhh', 700, 1800, 1200)),
                         {'hot_water_target_c': 70, 'hot_water_runtime_remaining_s': 1800,
                          'hot_water_pause_remaining_s': 1200})
        heater = bytearray(0x323 - 0x2e9)
        struct.pack_into('<H2xH', heater, 0x315 - 0x2e9, 3500, 3500)
        self.assertTrue(sample(1, 0x2e9, heater)['electric_heater_only'])
        self.assertNotIn('electric_heater_only', sample(1, 0x2e9, heater[:-1]))
        heater[0] = 100
        self.assertNotIn('electric_heater_only', sample(1, 0x2e9, heater))

    def test_frequency_through_hot_water_and_stop(self):
        cases = json.loads(Path(__file__).with_name('v170_frequency_fixtures.json').read_text())['frames']
        for case in cases:
            f = Frame(0, bytes.fromhex(case['raw']))
            self.assertTrue(valid_frame(f.raw))
            values = decode_fields(f)
            self.assertEqual(values['compressor_frequency_raw'], case['actual_frequency_raw'])
            self.assertEqual(values['compressor_output_w'], case['output_w'])
        self.assertEqual(cases[-1]['actual_frequency_raw'], 0)
        self.assertNotEqual(cases[-1]['legacy_frequency_raw'], 0)
        first = decode_fields(Frame(0, bytes.fromhex(cases[0]['raw'])))
        self.assertEqual(first['fan_duty_percent'], 60.9)
        self.assertEqual(first['condensing_pressure_bar'], 23.5)
        self.assertEqual(first['evaporator_pressure_bar'], 7.2)
        self.assertEqual(first['pressure_ratio'], 3.2)
        self.assertEqual(first['expansion_delta_k'], 25.3)
        self.assertFalse(first['electric_heater_only'])

    def test_panel_confirmed_heating_samples(self):
        samples = json.loads(Path(__file__).with_name('v170_panel_heating_fixtures.json').read_text())
        for sample in samples['observations']:
            power = Frame(0, bytes.fromhex(sample['power_reply']['raw']))
            status = Frame(0, bytes.fromhex(sample['preceding_status_reply']['raw']))
            self.assertTrue(valid_frame(power.raw))
            self.assertTrue(valid_frame(status.raw))
            self.assertEqual(power.device, status.device)
            decoded = decode_fields(power)
            self.assertAlmostEqual(decoded['compressor_frequency_raw'] / 10,
                                   sample['panel_frequency_hz'])
            self.assertEqual(decoded['compressor_output_w'], sample['panel_power_w'])
            self.assertEqual(decoded['additional_power_w'], sample['panel_additional_power_w'])
            self.assertEqual(status.read(0x18, 1), b'\x2a')
            # Evidence for this observed heating state, not all enum/bit meanings.

    def test_crc_rejects_corruption_and_truncation(self):
        for raw in FIXTURES.values():
            p = bytes.fromhex(raw)
            self.assertTrue(valid_frame(p))
            self.assertFalse(valid_frame(p[:-1]))
            self.assertFalse(valid_frame(p[:21]+bytes([p[21] ^ 1])+p[22:]))

    def test_short_sensor_reply_has_same_addresses(self):
        full = decode_fields(frame('010000'))
        short = decode_fields(frame('010400'))
        # These slow-changing sensors agree despite different sample times.
        for k in ('te0_c','te1_c','te2_c','te3_c','te10_c','te24_c'):
            self.assertEqual(full[k], short[k])
        self.assertEqual(short['pump_datetime'], '2026-10-24T23:30:31')
        self.assertEqual(short['te24_c'], 51.7)
        self.assertIsNone(frame('010400').read(0x63, 2))

    def test_short_counter_suffix(self):
        a = decode_fields(frame('050000'))
        b = decode_fields(frame('052c00'))
        # The four stage counters are before the shared 20-byte suffix.
        self.assertEqual(len(b), 5)
        for i, count in enumerate([24781, 12229, 7249, 3218], 1):
            key = f'heater_stage_{i}_starts_candidate'
            self.assertNotIn(key, b)
            self.assertEqual(a.pop(key), count)
        self.assertEqual(a, b)
        self.assertEqual(b['total_runtime_minutes'], 4747708)

    def test_float_candidates(self):
        values = decode_fields(frame('01b200'))
        for key in ('candidate_float_temperatures_00e1', 'candidate_float_temperatures_0111'):
            self.assertEqual(len(values[key]), 12)
            self.assertAlmostEqual(values[key][0], 10.3, places=3)
            self.assertAlmostEqual(values[key][7], 51.7, places=3)

    def test_settings_capture(self):
        settings = json.loads(Path(__file__).with_name('v170_settings_fixtures.json').read_text())['frames']
        decoded = {}
        for raw in settings.values():
            packet = bytes.fromhex(raw)
            self.assertTrue(valid_frame(packet))
            decoded.update(decode_fields(Frame(0, packet)))
        self.assertEqual(decoded['hot_water_setting_c'], 53.1)
        self.assertEqual(decoded['heating_curve'], 5)
        self.assertEqual(decoded['fan_mode'], 1)
        self.assertEqual(decoded['hot_water_max_runtime_minutes'], 30)
        self.assertEqual(decoded['hot_water_pause_minutes'], 20)
        self.assertEqual(decoded['hot_water_min_frequency_hz'], 30)
        self.assertEqual(decoded['hot_water_max_frequency_hz'], 55)
        self.assertEqual(decoded['extra_hot_water_target_c'], 70)
        self.assertEqual(decoded['extra_hot_water_minutes'], 180)
        self.assertEqual(decoded['normal_fan_percent'], 87)

    def test_six_byte_clock(self):
        raw = frame('010400').raw[:27] + b'\x00'
        decoded = decode_fields(Frame(0, raw))
        self.assertEqual(decoded['pump_datetime'], '2026-10-24T23:30:31')
        self.assertNotIn('weekday_raw', decoded)

    def test_event_records_cross_frame_boundaries(self):
        parts = [frame(r, 100+i) for i,r in enumerate(('03150d','03c70d','03790e'))]
        latest = {(p.device,p.bank,p.address): p for p in parts}
        result = event_snapshot(latest, parts[-1])
        self.assertEqual(len(result['records']), 30)
        self.assertTrue(all(r['datetime'] is not None for r in result['records']))
        self.assertEqual(result['header_raw'], 26)
        self.assertEqual(result['newest_first_slots'][:2], [25, 24])
        self.assertEqual(result['newest_first_slots'][-1], 26)
        self.assertEqual(result['latest_event']['state_raw'], 0)
        self.assertEqual(result['last_alarm']['alarm'], 'High gas pressure')
        self.assertEqual(result['last_alarm']['slot'], 22)
        self.assertEqual(result['records'][19]['alarm'], 'Filter change (probable)')
        self.assertEqual(result['records'][12]['datetime'], '2026-06-19T22:25:31')
        self.assertEqual(result['records'][25]['datetime'], '2026-10-16T07:50:45')
        self.assertIsNone(event_snapshot(latest, frame('03790e', 120)))
        del latest[parts[0].device,3,0xd15]
        self.assertIsNone(event_snapshot(latest, parts[-1]))
        # Another pump's blocks cannot complete this pump's history.
        latest['different',3,0xd15] = parts[0]
        self.assertIsNone(event_snapshot(latest, parts[-1]))

    def test_journal_integrity_and_wrap(self):
        def snapshot(cursor=0, kind=1, code=2, long_tail=False, gap=1,
                     corrupt=False, other=False, month=2, day=29, year=24):
            parts = [frame(r, 100+i*gap) for i,r in enumerate(('03150d','03c70d','03790e'))]
            head = bytearray(parts[0].raw)
            head[21] = cursor
            head[-1] = crc8(head[:-1])
            parts[0] = Frame(parts[0].time, bytes(head))
            tail = bytearray(parts[2].raw[:-1])
            if long_tail:
                tail.extend(bytes([0xab])*112)
            tail[10] = len(tail) + 1
            if other:
                tail[0] ^= 1
                tail[4] = crc8(tail[:4])
                tail[5] = crc8(bytes(255-x for x in tail[:4]))
            pos = 21 + 1 + 29*14 - 356
            tail[pos:pos+8] = bytes([day, month, year, 15, 1, 23, kind, code])
            tail.append(crc8(tail) ^ corrupt)
            parts[2] = Frame(parts[2].time, bytes(tail))
            return event_snapshot({(p.device, p.bank, p.address): p for p in parts}, parts[-1])

        # A clock change put an older timestamp into the newest slot.
        result = snapshot(long_tail=True)
        self.assertEqual(result['latest_event']['slot'], 29)
        self.assertEqual(result['last_alarm']['alarm'], 'Inverter alarm')
        self.assertEqual(result['last_alarm']['datetime'], '2024-02-29T15:01:23')
        self.assertNotIn('alarm', snapshot(kind=2)['latest_event'])
        for kwargs in (dict(cursor=30), dict(year=100), dict(gap=1.1), dict(gap=-1),
                       dict(day=0), dict(corrupt=True), dict(other=True)):
            with self.subTest(kwargs=kwargs):
                self.assertIsNone(snapshot(**kwargs))


if __name__ == '__main__':
    unittest.main()
