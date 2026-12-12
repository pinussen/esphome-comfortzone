import struct
import unittest

from diagnostics_v170 import audit, curve5
from pcap_decode_v170 import Frame, decode_fields, heater_stages
from test_register_coverage import reply


def decode(bank, address, payload):
    return decode_fields(Frame(1, reply(bank, address, payload)))


def power(frequency=0, additional=0, off=0, start=0):
    data = bytearray(0x329 - 0x2e9)
    for a, v in ((0x2e9, frequency), (0x313, frequency * 8), (0x315, additional),
                 (0x319, frequency * 8 + additional), (0x321, frequency * 2),
                 (0x323, off), (0x327, start)):
        struct.pack_into('<H', data, a - 0x2e9, v)
    return reply(1, 0x2e9, data)


class EX50DiagnosticsTest(unittest.TestCase):
    def test_schedule_alignment(self):
        data = bytes.fromhex('09050008 09130007 0a060008 0a130007 01020006')
        slots = decode(3, 0xf1e, data)['candidate_schedule']
        self.assertEqual(len(slots), 5)
        self.assertEqual(slots[-1], dict(address='0f2e', day_code=1, time='02:00', action_code=6))
        self.assertEqual(decode(3, 0xf2b, data[13:])['candidate_schedule'], slots[4:])
        self.assertEqual(decode(3, 0xf1e, data[:3]), {})
        self.assertEqual(decode(3, 0xf1e, bytes.fromhex('09180008 09200000 0a063c08 ff010006')), {})

    def test_flags_and_validity(self):
        flags = decode(1, 0x13, bytes.fromhex('04 00 00 a0 23 1e 00 00 16'))
        self.assertTrue(all(flags[key] for key in ('scheduled_boost_start', 'day_period',
                                                  'heating_demand', 'water_demand', 'defrost')))
        self.assertFalse(flags['cold_weather'] or flags['fireplace_mode'])
        self.assertFalse(flags['water_compressor_request'])
        self.assertTrue(decode(1, 0x17, bytes.fromhex('28 1e 00 00 16'))['water_compressor_request'])
        self.assertFalse(decode(1, 0x17, bytes.fromhex('28 06 00 00 10'))['water_compressor_request'])
        manual = decode(1, 0x13, bytes.fromhex('00 04 00 20 2b 2e 00 00 10'))
        self.assertFalse(manual['scheduled_boost_start'] or manual['defrost'])
        self.assertTrue(manual['fireplace_mode'])
        self.assertNotIn('scheduled_boost_start',
                         decode(1, 0x13, bytes.fromhex('00 04 00 a0 28 2e 00 00 10')))
        self.assertTrue(decode(1, 0x17, bytes.fromhex('38 2a 00 00 10'))['cold_weather'])
        self.assertEqual(decode(1, 0x17, bytes.fromhex('38 2a 00 00')), {})
        self.assertNotIn('defrost', decode(1, 0x17, bytes.fromhex('38 3a 00 00 16')))
        self.assertNotIn('water_demand', decode(1, 0x17, bytes.fromhex('38 2e ff 00 10')))

    def test_mask(self):
        self.assertEqual(heater_stages(0x3001), (0, 0))
        self.assertEqual(heater_stages(0x311e), (30, 6000))
        self.assertEqual(heater_stages(0x3012), (18, None))
        self.assertEqual(heater_stages(0xffff), (None, None))
        self.assertEqual(decode(1, 0x145, bytes.fromhex('0e30'))['ex50_heater_stage_w'], 3500)
        self.assertEqual(decode(1, 0x145, bytes.fromhex('0e')), {})

    def test_hot_water_request_is_distinct_from_demand(self):
        state = reply(1, 0x17, bytes.fromhex('23 0e 00 00 10'))
        f = power(additional=6000)
        heater = reply(1, 0x2d7, bytes(0x2e9 - 0x2d7) + f[21:-1])
        report = audit([(1, state), (1.3, heater), (1.5, f)])[0]['counts']
        self.assertEqual(report['water_request_checks'], 1)
        self.assertEqual(report['water_request_mismatch'], 0)
        self.assertEqual(report['water_without_bit08_with_heater'], 1)

    def test_aligned_settings(self):
        self.assertEqual(decode(0, 0x330, b'\xf6\xff')['cw_heater_allowed_candidate_k'], -1)
        self.assertEqual(decode(0, 0x33a, b'\xe8\x03')['circulation_pump_setting_candidate_percent'], 100)
        self.assertEqual(decode(0, 0x375, b'\x0f\x00')['hot_water_hysteresis_k'], 1.5)
        self.assertEqual(decode(0, 0x423, b'\x34\x03')['heating_max_frequency_hz'], 82)
        self.assertEqual(decode(0, 0x375, b'\x0f'), {})

    def test_curve_prediction_and_nearest_pairs(self):
        pts = (258, 300, 347, 376, 410, 444)
        self.assertEqual([curve5(t, pts) for t in (194, 100, 50, 0, -3, -50, -51)],
                         [180, 258, 300, 347, 348, 376, None])
        self.assertIsNone(curve5(-3, (260, *pts[1:])))
        curve = struct.pack('<h6hh4xh', -3, *pts, 434, 86)
        short = struct.pack('<h4xh24xh', 100, 231, 291)
        rows = [(0, reply(1, 0x1e5, curve)), (1, reply(1, 0x1f9, short)),
                (2, reply(1, 0x145, bytes.fromhex('0030'))), (3, power(additional=6000)),
                (3.1, reply(1, 0x145, bytes.fromhex('1e30'))),
                (3.5, reply(1, 0x17, bytes.fromhex('28 1a 00 00 16'))),
                (6, power(250, start=898)), (13, power(off=296))]
        counts = audit(rows)[0]['counts']
        for key in ('room_checks', 'curve_checks', 'stage_pairs', 'stage_nonzero', 'heater_only',
                    'defrost_pairs', 'defrost_with_heater', 'start_timer_near_900', 'stop_timer_near_300'):
            self.assertEqual(counts[key], 1, key)
        for key in ('stage_mismatch', 'room_mismatch', 'curve_mismatch', 'early_starts'):
            self.assertEqual(counts[key], 0, key)

    def test_wrong_address_bad_crc_reversal_and_old_samples_never_pair(self):
        stage = reply(1, 0x145, bytes.fromhex('0030'))
        bad = stage[:-1] + bytes([stage[-1] ^ 1])
        rows = [(1, stage), (3, power()), (3.01, bad),
                (3.05, reply(1, 0x145, bytes.fromhex('0030'), source=b'ABCD')),
                (3.1, reply(1, 0x145, bytes.fromhex('0030'), command=b'W')),
                (3.2, reply(1, 0x145, bytes.fromhex('0030'), prefix=9)),
                (2.9, stage), (7, power())]
        reports = audit(rows)
        self.assertEqual(len(reports), 2)
        self.assertTrue(all('stage_pairs' not in group['counts'] for group in reports))
        self.assertEqual(sum(r['counts'].get('power', 0) for r in reports), 2)
        self.assertEqual(sum(r['counts'].get('backward_time', 0) for r in reports), 1)
