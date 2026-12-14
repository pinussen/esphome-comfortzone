import struct
import unittest

from defrost_v170 import Status, Timer, audit, complete_runs, early_check, evaluate, paired_counts
from test_register_coverage import reply


def status(active, room=240, exhaust=0):
    data = bytearray(0x42 - 0x17)
    data[:5] = bytes.fromhex('28 1a 00 00 16' if active else '28 0a 00 00 10')
    struct.pack_into('<h6xh', data, 0x38 - 0x17, room, exhaust)
    return reply(1, 0x17, data)


def timer(seconds, threshold=96, **kwargs):
    return reply(1, 0x339, struct.pack('<HH', seconds, threshold), **kwargs)


class DefrostTest(unittest.TestCase):
    def test_outlook_only_uses_prior_samples_and_first_warning(self):
        samples = [Status(t, t == 80, 240, -50) for t in (0, 30, 60, 80)]
        power = [(5, 15, 510, 2100, 900), (10, 10, 290, 2100, 900)]
        result, = early_check(samples, power)
        self.assertEqual(result['forecast_s'], 75)
        self.assertEqual(result['error_s'], 0)
        self.assertEqual(result['fixed_error_s'], -25)
        self.assertEqual(early_check(samples[1:], power), [])
        self.assertEqual(early_check([Status(0, False, 240, -49)] + samples[1:], power), [])
        self.assertEqual(early_check(samples, [(1, 0, 510, 2100, 900),
                                               (2, 301, 510, 2100, 900),
                                               (3, 300, 510, 2100, 0)]), [])

    def test_outlook_distinguishes_misses_from_missing_followup(self):
        samples = [Status(t, False, 240, -90) for t in range(0, 181, 30)]
        power = [(5, 15, 510, 2100, 900)]
        for missing in (samples[:3], samples[0:1]+samples[2:]):
            self.assertEqual(early_check(missing, power)[0]['outcome'], 'interrupted')
        self.assertEqual(early_check(samples, power)[0]['outcome'], 'miss')

    def test_ramp_requires_paired_power_and_continuous_status(self):
        transition = reply(1, 0x17, bytes.fromhex('28 3a 00 00 10'))
        data = bytearray(0x33d - 0x2e9)
        for addr, value in [(0x2e9, 300), (0x313, 2100), (0x321, 750), (0x339, 125)]:
            struct.pack_into('<H', data, addr-0x2e9, value)
        power = reply(1, 0x2e9, data)
        samples = [(1, power), (2, transition), (8, transition), (9, power)]
        result, = audit(samples + [(24, status(True))])
        self.assertEqual(result['ramp'], dict(observed_starts=1, warned_starts=1,
                                              unmatched_samples=0, leads_s=[22]))
        for t, frame in [(16, reply(1, 0x17, bytes.fromhex('28 1a 00 00 10'))),
                         (60, status(False))]:
            result, = audit(samples + [(t, frame), (t+7, status(True))])
            self.assertEqual(result['ramp']['unmatched_samples'], 2)
            self.assertEqual(result['ramp']['warned_starts'], 0)
        result, = audit([(1, transition), (3, power), (10, timer(125)), (20, status(True))])
        self.assertEqual(result['ramp']['warned_starts'], 0)

    def test_forecast_uses_first_low_timer_and_independent_status(self):
        frames = [(0, status(False)), (5, status(True, exhaust=95)), (6, timer(125)),
                  (10, status(True, exhaust=96)), (11, timer(121)), (22, timer(110)),
                  (35, status(True, exhaust=105)), (60, status(True, exhaust=115)),
                  (90, status(True, exhaust=125)), (125, status(True, exhaust=135)),
                  (126, timer(1)), (130, status(True, exhaust=138)), (135, status(False))]
        result, = audit(frames)
        row, = result['events']
        self.assertEqual(row['lead_s'], 110)
        self.assertEqual(row['midpoint_error_s'], -0.5)
        self.assertTrue(row['end_in_window'])
        self.assertTrue(row['adaptive_within_1s'])
        self.assertEqual(row['adaptive_delay_s'], 125)
        self.assertEqual(row['threshold_c'], 9.6)

    def test_unknowns_gaps_and_open_runs(self):
        for middle in [Status(12, None, 240, 0), Status(60, True, 240, 0)]:
            seq = [Status(0, False, 240, 0), Status(10, True, 240, 0), middle,
                   Status(middle.time + 5, False, 240, 0)]
            self.assertEqual(list(complete_runs(seq)), [])
        self.assertEqual(list(complete_runs([Status(t, d, 240, 0) for t, d in
                                             [(1, True), (2, False), (3, True)]])), [])

    def test_missing_fields_and_forecast_misses_remain_visible(self):
        seq = [Status(t, active, None, None) for t, active in
               [(0, False), (5, True), (10, True), (15, False)]]
        missed, = evaluate(seq, [Timer(6, 105, 96), Timer(8, 4, 96)])
        self.assertFalse(missed['end_within_1s'])
        self.assertNotIn('adaptive_within_1s', missed)
        no_timer, = evaluate(seq, [Timer(6, 118, 96)])
        self.assertNotIn('lead_s', no_timer)

    def test_pairing_and_sentinel(self):
        seq = [Status(5, True, 241, -1), Status(15, False, 241, 130)]
        result = paired_counts(seq, [Timer(6, 123, 999), Timer(14, 80, 96), Timer(17, 0, 0)])
        self.assertEqual(result['pairs'], 2)
        self.assertEqual(result['sentinel_disagreements'], 0)
        self.assertEqual(result['threshold_matches'], 1)
        self.assertEqual(result['plateau_matches'], 1)
        self.assertEqual(result['low_outside_defrost'], 1)

    def test_ignore_unrelated_or_incomplete_timers(self):
        bad = timer(100)
        bad = bad[:-1] + bytes([bad[-1] ^ 1])
        reports = audit([(0, status(False)), (5, status(True)), (6, bad),
                         (7, timer(100, source=b'ABCD')), (8, timer(100, prefix=9)),
                         (9, reply(1, 0x339, b'\x64\x00\x60')),
                         (10, status(True)), (12, status(False))])
        self.assertEqual(len(reports), 2)
        result = next(r for r in reports if r['complete_runs'])
        self.assertEqual(result['checks']['end_in_window']['tested'], 0)
