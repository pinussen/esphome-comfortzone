#!/usr/bin/env python3
"""Check EX50 defrost timing hypotheses offline, one PCAP and endpoint at a time."""
import argparse
from bisect import bisect_left
from collections import Counter, defaultdict
from datetime import datetime, timezone
import json
from pathlib import Path
import struct
from typing import NamedTuple

from pcap_decode_v170 import Frame, PREFIX, decode_flags, packets, valid_frame

MAX_GAP = 45
# Leave headroom below the observed 118–126 s plateau and its one-second dips.
COUNTDOWN_MAX = 110


class Status(NamedTuple):
    time: float
    active: bool | None
    room: int | None  # TE3 and TE7 in tenths of a degree
    exhaust: int | None
    transition: bool = False


class Timer(NamedTuple):
    time: float
    seconds: int
    threshold: int
    ramp_power: bool = False


def complete_runs(status):
    """Require a known inactive sample on each side and no long status gap."""
    start = None
    for i in range(1, len(status)):
        prev, cur = status[i-1:i+1]
        if (prev.active is None or cur.active is None or
                not 0 < cur.time - prev.time <= MAX_GAP):
            start = None
        elif cur.active and not prev.active:
            start = i
        elif start is not None and not cur.active:
            yield start, i
            start = None


def paired_counts(status, timers):
    counts = Counter()
    for t, seconds, threshold, _ in timers:
        i = bisect_left(status, (t,))
        close = status[max(0, i-1):i+1]
        if not close:
            continue
        s = min(close, key=lambda x: abs(t - x.time))
        if abs(t - s.time) >= 2:
            continue
        if 0 < seconds <= COUNTDOWN_MAX:
            counts['low_samples'] += 1
            counts['low_outside_defrost'] += s.active is not True
        if s.room is None:
            continue
        counts['pairs'] += 1
        counts['sentinel_disagreements'] += (threshold == 999) != (s.exhaust <= 0)
        if threshold != 999:
            counts['threshold_samples'] += 1
            counts['threshold_matches'] += threshold == 2 * s.room // 5
        if s.active and s.exhaust < 2 * s.room // 5:
            counts['plateau_samples'] += 1
            counts['plateau_matches'] += 30000 // s.room - seconds in (0, 1)
    return dict(counts)


def ramp_check(status, timers):
    """Compare the first indication with the next observed off-to-on edge."""
    starts = [i for i in range(1, len(status)) if status[i].active and
              status[i-1].active is False and 0 < status[i].time - status[i-1].time <= MAX_GAP]
    leads = {}
    unmatched = 0
    for sample in timers:
        if not sample.ramp_power or not 118 <= sample.seconds <= 127 or not status:
            continue
        t = sample.time
        i = bisect_left(status, (t,))
        j = min(range(max(0, i-1), min(i+1, len(status))), key=lambda k: abs(status[k].time-t))
        s = status[j]
        if not s.transition or s.active is not False or abs(s.time-t) >= 2:
            continue
        # Both packets must be available before a warning is possible.
        warning = max(t, s.time)
        k = bisect_left(starts, j+1)
        if k < len(starts):
            edge = starts[k]
            lead = status[edge].time - warning
            if 0 < lead <= 90 and all(status[n].active is False and
                    0 < status[n+1].time-status[n].time <= MAX_GAP for n in range(j, edge)):
                leads.setdefault(edge, round(lead, 3))
                continue
        unmatched += 1
    return dict(observed_starts=len(starts), warned_starts=len(leads),
                unmatched_samples=unmatched, leads_s=list(leads.values()))


def early_check(status, power_samples):
    """Issue a single five-minute outlook using only data received so far.

    Compare with the first observed active status. Keep interrupted traces
    separate even if an active sample eventually appears after the gap.
    """
    results = []
    armed = True
    for t, run, hz10, output, power in sorted(power_samples):
        if run > 300 and run <= 3000:
            armed = True
        if not (armed and 0 < run <= 300 and 0 < hz10 <= 1000 and output and power):
            continue
        i = bisect_left(status, (t,)) - 1
        if i < 0:
            continue
        s = status[i]
        if s.active is not False or s.exhaust is None or s.exhaust > -50 or t-s.time > MAX_GAP:
            continue
        armed = False
        delay = min(85, max(10, (hz10-270)/4))
        forecast = run + delay
        row = dict(run_s=run, hz=hz10/10, forecast_s=forecast, outcome='interrupted')
        results.append(row)
        for j in range(i+1, len(status)):
            nxt = status[j]
            if nxt.active is None or not 0 < nxt.time-status[j-1].time <= MAX_GAP:
                break
            lead = nxt.time-t
            if lead > run + 120:
                row['outcome'] = 'miss'
                break
            if nxt.active:
                row.update(outcome='start', observed_s=round(lead, 3),
                           error_s=round(forecast-lead, 3),
                           fixed_error_s=round(run+35-lead, 3))
                break
    return results


def crossing(samples, condition):
    """Bracket the first crossing. Do not interpolate across missing readings."""
    for i, s in enumerate(samples):
        if s.room is None:
            return None
        if condition(s):
            return (samples[i-1].time, s.time, s.room) if i else None
    return None


def evaluate(status, timers):
    for a, b in complete_runs(status):
        run = status[a:b]
        last, after = run[-1].time, status[b].time
        row = dict(first_utc=datetime.fromtimestamp(run[0].time, timezone.utc).isoformat(),
                   end_window_s=round(after-last, 3))
        # Use the first low reading only. Later readings cannot move the forecast.
        left = bisect_left(timers, (run[0].time,))
        right = bisect_left(timers, (last,))
        first = next((x for x in timers[left:right] if 0 < x.seconds <= COUNTDOWN_MAX), None)
        if first:
            predicted = first.time + first.seconds
            row.update(lead_s=first.seconds, end_in_window=last <= predicted <= after,
                       end_within_1s=last-1 <= predicted <= after+1,
                       midpoint_error_s=round(predicted-(last+after)/2, 3))
            # Compare two possible starting conditions against the same implied expiry.
            for label, condition in [('adaptive', lambda s: s.exhaust >= 2 * s.room // 5),
                                     ('fixed_ge10', lambda s: s.exhaust >= 100),
                                     ('fixed_gt10', lambda s: s.exhaust > 100)]:
                window = crossing(run, condition)
                if window:
                    lo, hi, room = window
                    delay = 30000 // room if label == 'adaptive' else 120
                    row[label + '_within_1s'] = lo - 1 <= predicted - delay <= hi + 1
                    if label == 'adaptive':
                        row['room_c'] = room / 10
                        row['threshold_c'] = (2 * room // 5) / 10
                        row['adaptive_delay_s'] = delay
        yield row


def audit(stream):
    groups = defaultdict(lambda: ([], [], []))
    for t, raw in stream:
        if raw[11:19] != b'r' + PREFIX + b'\x01' or not valid_frame(raw):
            continue
        f = Frame(t, raw)
        status, timers, power_samples = groups[f.device, raw[:4].hex()]
        if flags := f.read(0x17, 5):
            room = exhaust = None
            if data := f.read(0x38, 10):
                room, exhaust = struct.unpack('<h6xh', data)
                if not (0 < room <= 500 and -500 <= exhaust <= 500):
                    room = exhaust = None
            status.append(Status(t, decode_flags(f).get('defrost'), room, exhaust,
                                 flags[1] in (0x3a, 0x3c, 0x3e)))
        if data := f.read(0x339, 4):
            ramp = False
            if f.read(0x2e9, 0x331-0x2e9):
                hz10, output, power, run = (int.from_bytes(f.read(a, 2), 'little')
                                            for a in (0x2e9, 0x313, 0x321, 0x32f))
                ramp = run == 0 and 0 < hz10 <= 1000 and output > 0 and power > 0
                power_samples.append((t, run, hz10, output, power))
            timers.append(Timer(t, *struct.unpack('<HH', data), ramp))
    reports = []
    for (device, recipient), (status, timers, power_samples) in sorted(groups.items()):
        status.sort(key=lambda x: x.time)
        timers.sort(key=lambda x: x.time)
        events = list(evaluate(status, timers))
        checks = {}
        for key in ('end_in_window', 'end_within_1s', 'adaptive_within_1s',
                    'fixed_ge10_within_1s', 'fixed_gt10_within_1s'):
            seen = [row[key] for row in events if key in row]
            checks[key] = dict(matches=sum(seen), tested=len(seen))
        reports.append(dict(device=device, recipient=recipient, pairs=paired_counts(status, timers),
                            ramp=ramp_check(status, timers),
                            early=early_check(status, power_samples),
                            complete_runs=len(events), checks=checks, events=events))
    return reports


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('paths', nargs='+', type=Path)
    args = parser.parse_args()
    print(json.dumps([dict(file=str(path), streams=audit(packets(path))) for path in args.paths],
                     indent=2))
