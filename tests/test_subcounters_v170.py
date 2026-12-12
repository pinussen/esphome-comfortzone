import struct
import unittest

from diagnostics_v170 import audit
from pcap_decode_v170 import Frame, decode_fields
from test_diagnostics_v170 import power
from test_register_coverage import reply


def sample(c, a, w, running, seconds, **kw):
    return reply(1, 0x371, struct.pack('<HH2xH2xBB', c, a, w, running, seconds), **kw)


def start(position, hold, ramp, delay, running, seconds, **kw):
    head = struct.pack('<HBB3xB4x', position, hold, ramp, delay)
    counters = sample(0, 0, 0, running, seconds)[21:-1]
    return reply(1, 0x365, head + counters, **kw)


def check(frames):
    report, = audit(frames)
    return report['subcounter_evidence']


class EX50Subcounters(unittest.TestCase):
    def test_circulation_matches_output_and_routed_heat(self):
        def command(raw):
            return reply(1, 0x2c9, struct.pack('<H', raw) + bytes(0x2e9 - 0x2cb) +
                         power(300)[21:-1])
        water = reply(1, 0x145, bytes.fromhex('21 31'))
        heat = reply(1, 0x145, bytes.fromhex('01 31'))
        frames = [(1, command(550)), (1.3, water), (1.5, sample(0, 0, 0, 0, 0)),
                  (8, command(550)), (8.5, sample(16800, 0, 16800, 7, 7)), (8.7, water),
                  (15, command(550)), (15.5, sample(33600, 0, 16800, 14, 14)), (15.8, heat),
                  (22, command(600)), (22.5, sample(14400, 0, 33600, 21, 21)), (22.7, heat),
                  (29, command(300)), (29.3, heat)]
        info, = audit(frames)
        c = info['counts']
        self.assertEqual(c['circulation_output_checks'], 4)
        self.assertEqual(c['circulation_output_mismatch'], 1)
        self.assertEqual(c['circulation_idle_with_power'], 1)
        self.assertEqual(c['circulation_other'], 1)
        self.assertEqual(info['subcounter_evidence']['circulation_water_checks'], 2)
        self.assertEqual(info['subcounter_evidence']['circulation_water_mismatch'], 1)
        for raw in [299, 1001, 65535]:
            self.assertNotIn('candidate_circulation_command_pct', decode_fields(Frame(0, command(raw))))
        for raw in [300, 550, 600, 1000]:
            fields = decode_fields(Frame(0, command(raw)))
            self.assertEqual(fields['candidate_circulation_command_pct'], raw / 10)

    def test_pressure_temperature_map_is_per_stream(self):
        def pair(temp, pressure, **kw):
            return reply(1, 0x2cb, struct.pack('<hh', temp, pressure), **kw)
        frames = [(1, pair(333, 211)), (2, pair(333, 211)), (3, pair(334, 212)),
                  (4, pair(333, 212)), (5, pair(333, -1)), (6, pair(333, 209, source=b'ABCD'))]
        reports = audit(frames)
        counts = sorted((s['counts']['pressure_temperature_samples'], s['counts']['pressure_temperatures'],
                         s['counts']['pressure_temperature_conflicts']) for s in reports)
        self.assertEqual(counts, [(1, 1, 0), (4, 2, 1)])

    def test_candidate_startup_bounds_and_independent_fields(self):
        def decode(data):
            return decode_fields(Frame(1, data))
        frames = [start(65535, 7, 30, 2, 1, 1), start(200, 11, 30, 2, 1, 1),
                  start(200, 7, 31, 2, 1, 1), start(200, 7, 30, 6, 1, 1)]
        for item in frames:
            self.assertNotIn('candidate_startup', decode(item))
            self.assertIn('subcounters', decode(item))
        data = start(200, 7, 30, 2, 1, 1)[21:-1]
        for item in (reply(0, 0x365, data), reply(1, 0x365, data[:7]),
                     reply(1, 0x366, data[1:]), reply(1, 0x365, data, prefix=9)):
            self.assertNotIn('candidate_startup', decode(item))
        self.assertEqual(decode(reply(1, 0x365, data[:8]))['candidate_startup'],
                         dict(position_raw=200, hold_s=7, ramp_s=30, delay_s=2))
        for word, bit, preparing in [(0x3000, False, False), (0x3120, True, True),
                                     (0x3101, True, False), (0x3001, False, False)]:
            fields = decode(reply(1, 0x145, struct.pack('<H', word)))
            self.assertIs(fields['output_bit_0100'], bit)
            self.assertIs(fields['candidate_compressor_prestart'], preparing)
        self.assertNotIn('candidate_compressor_prestart',
                         decode(reply(1, 0x145, b'\xff\xff')))

    def test_start_sequence_and_separate_idle(self):
        # A nonzero delay with a zero position also occurs during idle.
        prep = reply(1, 0x145, bytes.fromhex('00 31'))
        run = reply(1, 0x145, bytes.fromhex('01 31'))
        frames = [(1, start(0, 0, 30, 5, 58, 50)), (7.5, power()), (7.7, prep),
                  (8, start(200, 9, 30, 4, 58, 57)), (15, start(200, 2, 26, 0, 0, 4)),
                  (15.5, power(271)), (15.6, run), (22, start(205, 5, 19, 0, 7, 11))]
        info, = audit(frames)
        self.assertEqual(info['counts']['prestart_words'], 1)
        self.assertEqual(info['counts']['output_words'], 2)
        self.assertEqual(info['counts']['run_without_0100'], 0)
        self.assertEqual(info['startup_evidence'], dict(
            samples=4, delay_active=1, delay_position_200=1, delay_power_checks=1,
            delay_running=0, prestart_pairs=1, prestart_position_200=1,
            prestart_power_checks=1, prestart_running=0, delay_exit_checks=1,
            delay_exit_mismatch=0, ramp_checks=1, ramp_mismatch=0,
            hold_checks=1, hold_position_changes=0, hold_timer_mismatch=0))

    def test_startup_exceptions_and_gaps_are_visible(self):
        frames = [(1, start(205, 10, 30, 3, 10, 1)), (1.3, power(250)),
                  (8, start(206, 4, 27, 0, 12, 8)), (15, start(207, 7, 21, 0, 19, 15)),
                  (82, start(200, 10, 30, 5, 19, 22))]
        info = audit(frames)[0]['startup_evidence']
        for key in ('delay_running', 'delay_exit_mismatch', 'hold_position_changes',
                    'hold_timer_mismatch', 'ramp_mismatch', 'ramp_checks'):
            self.assertEqual(info[key], 1)
        self.assertEqual(info['delay_position_200'], 1)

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
