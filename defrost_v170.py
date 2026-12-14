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


class Timer(NamedTuple):
    time: float
    seconds: int
    threshold: int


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
    for t, seconds, threshold in timers:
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
    groups = defaultdict(lambda: ([], []))
    for t, raw in stream:
        if raw[11:19] != b'r' + PREFIX + b'\x01' or not valid_frame(raw):
            continue
        f = Frame(t, raw)
        status, timers = groups[f.device, raw[:4].hex()]
        if f.read(0x17, 5):
            room = exhaust = None
            if data := f.read(0x38, 10):
                room, exhaust = struct.unpack('<h6xh', data)
                if not (0 < room <= 500 and -500 <= exhaust <= 500):
                    room = exhaust = None
            status.append(Status(t, decode_flags(f).get('defrost'), room, exhaust))
        if data := f.read(0x339, 4):
            timers.append(Timer(t, *struct.unpack('<HH', data)))
    reports = []
    for (device, recipient), (status, timers) in sorted(groups.items()):
        status.sort(key=lambda x: x.time)
        timers.sort(key=lambda x: x.time)
        events = list(evaluate(status, timers))
        checks = {}
        for key in ('end_in_window', 'end_within_1s', 'adaptive_within_1s',
                    'fixed_ge10_within_1s', 'fixed_gt10_within_1s'):
            seen = [row[key] for row in events if key in row]
            checks[key] = dict(matches=sum(seen), tested=len(seen))
        reports.append(dict(device=device, recipient=recipient, pairs=paired_counts(status, timers),
                            complete_runs=len(events), checks=checks, events=events))
    return reports


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('paths', nargs='+', type=Path)
    args = parser.parse_args()
    print(json.dumps([dict(file=str(path), streams=audit(packets(path))) for path in args.paths],
                     indent=2))
