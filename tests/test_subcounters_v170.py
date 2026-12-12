import struct
import unittest

from diagnostics_v170 import audit
from pcap_decode_v170 import Frame, decode_fields
from test_diagnostics_v170 import power
from test_register_coverage import reply


def sample(c, a, w, running, seconds, **kw):
    return reply(1, 0x371, struct.pack('<HH2xH2xBB', c, a, w, running, seconds), **kw)


def check(frames):
    report, = audit(frames)
    return report['subcounter_evidence']


class EX50Subcounters(unittest.TestCase):
    def test_group_integrity(self):
        def decode(data):
            return decode_fields(Frame(1, data)).get('subcounters')
        data = sample(35999, 35500, 25, 59, 0)
        expected = dict(compressor_heat_ws=35999, heater_heat_ws=35500,
                        hot_water_heat_ws=25, compressor_seconds=59, total_seconds=0)
        self.assertEqual(decode(data), expected)
        self.assertEqual(decode(reply(1, 0x365, bytes(12) + data[21:-1] + bytes(42))), expected)
        for invalid in [reply(1, 0x371, data[21:-2]), reply(1, 0x377, data[27:-1]),
                        reply(0, 0x371, data[21:-1]), sample(0, 0, 0, 0, 0, prefix=9),
                        sample(36000, 0, 0, 0, 0), sample(0, 65535, 0, 0, 0),
                        sample(0, 0, 36000, 0, 0), sample(0, 0, 0, 60, 0),
                        sample(0, 0, 0, 0, 60)]:
            self.assertIsNone(decode(invalid))

    def test_two_wraps_and_minute_skew(self):
        # 2.4 kW compressor and 6 kW heater for 7 s. 42 kJ advances the
        # heater remainder from 35 kJ to 5 kJ, crossing 36 kJ twice.
        p = power(300, 6000)
        water = reply(1, 0x17, bytes.fromhex('28 2e 00 00 10'))
        meter = reply(5, 0x2c, struct.pack('<5I', 20, 40, 50, 60, 70))
        frames = [(1, water), (1.3, p), (1.5, sample(20000, 35000, 16000, 56, 59)),
                  (2.2, meter), (8, water), (8.5, sample(800, 5000, 2800, 3, 6)),
                  (8.6, p), (9.2, meter)]
        info = check(frames)
        for key in ('compressor', 'heater', 'water', 'runtime', 'demand_water'):
            self.assertEqual(info[key + '_checks'], 1)
            self.assertEqual(info[key + '_mismatch'], 0)
        self.assertEqual(info['minute_mismatch'], 1)
        self.assertEqual(info['minute_error_over_one'], 0)
        self.assertEqual(info['heat_vs_input_checks'], 1)
        self.assertEqual(info['heat_matches'], 1)
        self.assertEqual(info['input_matches'], 0)

    def test_output_routing_despite_changed_request(self):
        # Demand may have cleared while the compressor is still winding down.
        status = reply(1, 0x17, bytes.fromhex('28 28 00 00 10'))
        stage = reply(1, 0x145, bytes.fromhex('21 31'))
        info = check([(1, status), (1.1, stage), (1.4, sample(0, 0, 0, 50, 0)),
                      (8, status), (8.3, sample(11177, 0, 11177, 55, 7)), (8.5, stage)])
        self.assertEqual(info['demand_heating_mismatch'], 1)
        self.assertEqual(info['output_water_checks'], 1)
        self.assertEqual(info['output_water_mismatch'], 0)
        self.assertEqual(info['output_runtime_positive'], 1)
        self.assertEqual(info['output_runtime_mismatch'], 1)

    def test_compressor_bit_compared_to_measured_seconds(self):
        on = reply(1, 0x145, bytes.fromhex('01 31'))
        off = reply(1, 0x145, bytes.fromhex('00 31'))
        info = check([(1, on), (1.3, sample(0, 0, 0, 59, 2)),
                      (8, on), (8.3, sample(10000, 0, 0, 6, 9)),
                      (15, off), (15.3, sample(14000, 0, 0, 9, 16)),
                      (22, off), (22.3, sample(14000, 0, 0, 9, 23))])
        self.assertEqual(info['output_runtime_positive'], 1)
        self.assertEqual(info['output_runtime_checks'], 2)
        self.assertEqual(info['output_runtime_mismatch'], 0)

    def test_missing_ambiguous_and_contradictory(self):
        status = reply(1, 0x17, bytes.fromhex('28 1a 00 00 16'))
        p = power(0, 6000)
        frames = [(1, status), (1.1, p), (1.5, sample(0, 0, 0, 20, 1)),
                  (7, status), (7.2, p), (7.5, sample(0, 0, 0, 20, 7))]
        self.assertNotIn('demand_heating_checks', check(frames))  # 36 kJ looks like zero
        frames += [(14, status), (14.2, p), (14.5, sample(0, 6000, 300, 21, 14))]
        info = check(frames)
        self.assertEqual(info['runtime_mismatch'], 1)
        self.assertEqual(info['demand_heating_mismatch'], 1)
        self.assertEqual(info['heater_positive'], 2)
        self.assertEqual(info['heater_mismatch'], 0)
        # A long gap, backwards capture time or a wrong seconds delta must
        # not bridge the observations.
        one = sample(2, 0, 2, 0, 12)
        self.assertEqual(check([(1, one), (65, one), (70, one), (0, one)]),
                         dict(samples=4, skipped_intervals=2))
        # A nearby power reply is needed at both ends.
        self.assertNotIn('heater_checks', check([(1, sample(0, 0, 0, 0, 1)),
                                                 (3, p), (7, p), (8, sample(0, 0, 0, 0, 8))]))

    def test_sources_and_crc(self):
        bad = sample(1, 1, 1, 1, 1)
        reports = audit([(1, sample(2, 0, 1, 0, 1)), (2, bad[:-1] + bytes([bad[-1] ^ 1])),
                         (8, sample(3, 0, 1, 0, 8, source=b'ABCD'))])
        self.assertEqual([x['subcounter_evidence'] for x in reports], [{'samples': 1}] * 2)
