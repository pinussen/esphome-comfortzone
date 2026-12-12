# EX50 protocol 170: electricity versus heat counters

Analysis 2026-11-14. These are accumulated counters, not daily totals. The
start/reset epoch is not verified: say "since commissioning or last reset",
not guaranteed lifetime totals. The panel values supplied by the user were
73,333.02 kWh (Comp energy), 6,642.99 kWh (Add energy), and 13,354.04 kWh
(HW energy), consistent with continuation of the captured counters.

## Findings and Home Assistant use

| Existing entity | Register | Capture-supported meaning | Electrical energy dashboard |
| --- | --- | --- | --- |
| Compressor energy | 05:002c, u32 / 100 | Accumulated compressor **heat output**, as estimated/reported by the pump | Do not use as compressor electricity |
| Additional energy | 05:0030, u32 / 100 | Accumulated electric-heater contribution; matches integrated heater watts | Suitable for heater consumption, subject to the pump's own accuracy |
| Hot water energy | 05:0034, u32 / 100 | Evidence supports accumulated **heat delivered to hot water**, including heater contribution | Do not use as hot-water electricity |

The three counters do **not** provide a verified persistent compressor
electricity counter. Dividing accumulated heat by a fixed COP would not fix
this: COP varies. A dedicated electricity meter remains the robust way to
cover compressor electricity during ESP32 downtime and auxiliary loads.

The existing Total Daily Input Energy is calculated in ESPHome from 01:0321
(compressor electrical input), not from 05:002c. The Heating/Water daily input
totals allocate only recognised observations and can therefore sum to less
than the input total. Counter semantics must not be changed just to eliminate
that difference. Existing entity IDs and firmware are unchanged by this analysis.

## Seven-day comparison

Source: `comfortzone-week-20261028-205459/data/capture.pcap`, from
2026-10-28 through 2026-11-04. 2,532,329 packets; 68,013 complete power replies
and 68,024 complete counter replies from endpoint `656fde02:41444452`.
There were no decreasing counter observations. The matched interval is
604,786.38 s; bounded power coverage is 99.7417%.

| Counter increase | Matching integrated power | Competing interpretation |
| --- | --- | --- |
| Comp energy: **275.48 kWh** | Compressor heat output: **273.490 kWh** | Compressor electricity: **101.420 kWh** |
| Add energy: **10.51 kWh** | Heater power: **10.516 kWh** | — |
| HW energy: **27.95 kWh** | Candidate water heat + heater: **26.860 kWh** | Candidate water electricity + heater: **14.991 kWh** |

There are 334 non-overlapping approximately 30-minute windows, 325 with at
least 98% power coverage. Mean absolute window error for Comp energy is
0.00730 kWh against heat output versus 0.51098 kWh against electrical input.
For Add energy versus heater power it is 0.00042 kWh.

Eight well-covered windows have at least 95% of compressor heat in the
water candidate mode, with at least 0.05 kWh water heat each. In those windows:

- HW counter increase: **8.36 kWh**.
- Integrated compressor water heat + heater: **8.330 kWh**.
- Integrated compressor water electricity + heater: **4.187 kWh**.
- Mean absolute window error against water heat: **0.00499 kWh**, comparable
  with the counters' 0.01 kWh resolution.

The whole-week water allocation is less complete than the total power
coverage: missing/unrecognised status can lose allocation even when power is
available. The approximately 1.09 kWh difference is not filled by scaling or
guessing. The result supports the energy type and inclusion of heater heat;
it is not a complete proof of every transition/profile or physical accuracy.

The independent panel-session capture on 2026-11-14 also supports the result:
Comp energy increased 0.27 kWh versus integrated heat 0.267 kWh and input
0.120 kWh. Add energy increased 0.02 kWh versus integrated heater 0.0217 kWh.

## Method and reproducibility

`energy_counters_v170.py` accepts only complete CRC-valid protocol-170 replies,
separates source/destination pairs, matches integrals to counter timestamps,
rejects out-of-range power, and splits windows at decreasing counters. It
uses a left hold for at most 45 seconds, reports coverage, and never scales
the integral up to compensate for missing traffic. This is comparison of
the pump's own telemetry, not calibration against an independent meter.

The strict water candidates require status within 2 seconds of power. The
separate recent candidates allow 45 seconds and status second byte 2C/2E.
The heater-water hypothesis also includes 0E. These are explicitly offline
hypotheses and do not add generic status bits or new HA operating modes.

```sh
python3 energy_counters_v170.py /path/to/capture.pcap --output /tmp/energy.json
python3 -m unittest discover -s tests -p test_energy_counters.py
```

Full local results are saved in
`/home/bjwl/comfortzone-energy-analysis-20261114/week.json` and `panel.json`.
No new capture or pump register writes were needed.

## Next work

Keep the three daily electrical entities separate from these cumulative heat
counters. Investigate better mode allocation to reduce unassigned electricity,
and search unclassified register ranges for a genuine cumulative electrical
input counter. If none is found, ESPHome integration cannot reconstruct an
unobserved outage. Exposing clearer heat labels/derived heat totals is a
separate change requiring care with existing HA entity IDs and statistics.


## Allocation audit and correction, 2026-11-14

`allocation_audit_v170.py` reproduces the status/power association rules at
message timestamps. It splits integration at each expiry and reports the
reason why otherwise-known electrical input cannot be allocated. This is
an event-time left-hold approximation, not an exact simulation of the ESPHome
one-second right-integration schedule or historical HA statistics.

Replaying the complete week with the 45-second freshness bound:

| Rule | Total compressor electricity | Allocated heating + water | Allocated fraction |
| --- | --- | --- | --- |
| Previous pairing overwritten at every power reply | 101.422 kWh | 59.889 kWh | 59.05% |
| Preserve a previously confirmed, unchanged fresh status | 101.422 kWh | 95.969 kWh | 94.62% |
| Experimental 45-second initial pairing (not implemented) | 101.422 kWh | 96.319 kWh | 94.97% |

The old two-second pairing test accounted for 38.579 kWh of excluded input.
This explains a large total-versus-parts discrepancy without any excess power
measurement: known input continued into the total while both allocations
became unavailable. The raw capture can also miss packets in forwarding, so
these percentages are evidence from replay, not a guaranteed live loss rate.

The implemented correction preserves a confirmed association only while
status is unchanged and no older than 45 seconds. A new or changed status
still needs a power reply within 2 seconds. No new status interpretations,
heater assumptions or relaxed initial pairing were added.

After the correction, replay still leaves 5.453 kWh unallocated: 3.101 kWh
under the heater-active guard, 1.038 kWh lacking an initial close pair,
0.836 kWh under unmapped profiles and 0.478 kWh with expired status. These
amounts are not silently assigned to heating or hot water. The firmware
update cannot repair past daily-counter omissions.

```sh
python3 allocation_audit_v170.py /path/to/capture.pcap --output /tmp/allocation.json
python3 scan_energy_counters_v170.py /path/to/capture.pcap --sample-s 300 --output /tmp/candidates.json
```


### Sampling-method check

On 67,802 consecutive power intervals no longer than 45 s in the same week,
left integration gives 98.5006 kWh and right integration 98.4477 kWh, a 0.054%
difference. These intervals cover 593,781.52 s; 210 longer gaps are excluded
from both methods, so this is not the whole-week 101.422 kWh integral. This
comparison does not prove meter accuracy or rule out missing samples, but
shows that left-versus-right integration is far too small to explain the
reported total-versus-parts discrepancy. ESPHome currently uses one-second
right integration of its latest valid input-power state.


### Search for an independent electrical energy counter

The full week was scanned across 39 observed reply ranges in banks 0, 1, 3,
4 and 5. At every byte offset, complete unsigned 16/24/32/64-bit fields and
32/64-bit floating-point fields were interpreted in both endian orders.
Fields were not assembled across replies or mixed between endpoints.

The search examined 37,579 numeric interpretations (not 37,579 independent
registers). Range snapshots were sampled no more than once per 300 seconds.
5,761 interpretations had at least 12 increases and 12 well-covered half-hour
windows for comparison. Of these, 109 had no observed decreases and 305 had
at most eight. Very coarse counters, other encodings and unobserved registers
are not ruled out by this search.

No new credible cumulative compressor electricity counter emerged. The best
monotone input-correlated field is already-known `05:002c` compressor heat:
its fitted relative RMS increment error is 7.07% against input but 0.88%
against output. Byte-shifted/truncated/float interpretations of those same
bytes are aliases, not independent discoveries. Compressor-runtime fields
fit running hours much better than input; other near-monotone candidates
outside the known counter block fit elapsed time better than electrical input.
A fitted scale alone is insufficient evidence of energy semantics.

Full results: `/home/bjwl/comfortzone-energy-analysis-20261114/counter-search.json`.
The original 60-second-resolution attempt was stopped to bound processing
cost; the completed, reported scan uses 300 seconds. The scanner tests include
an unknown synthetic electrical counter that must be found and distinguished
from elapsed time, plus CRC/source separation and reset handling.

The practical next step is deploying the tested pairing-retention fix and
comparing **new increments over the same interval**. Existing daily deficits
will remain; waiting alone or renaming heat counters does not fill them.

## Cold-weather allocation on 2026-11-28

Four paired EX50 observations of `382a000010` had a heating request, zero
water request, 1324–1571 W compressor input and zero heater power. In a
50-minute run the hot-water heat counter held steady and the tank cooled by
0.5 °C. Four runs of `382e000010` accounted for a 3.09 kWh increase in the
hot-water heat counter. The evening run raised the tank from 51.6 to 53.0 °C.

The first status byte switched between `28` and `38` at +0.5 and −0.5 °C
on the pump’s outdoor sensor on both November 26 and 28. Firmware recognizes
the two exact five-byte profiles using the usual fresh status/power pairing.
A positive heater reading still leaves compressor allocation unknown.
`383a000010` and `383e000010` remain candidates for passive capture.

## EX50 heater diagnostics on 2026-12-12

The optional package now shows an estimated heater destination using the
output word, water demand and measured heater power. It is a text diagnostic.
The daily compressor allocation rules, COP calculations and HA energy inputs
are unchanged. Four candidate activation counters are disabled by default.
They count switching events and must stay outside energy sums.

An example from the Monday water boost on 30 November, 02:00:07–02:36:24
local capture time, illustrates why these distinctions matter. Over that
window `Additional energy` rose 3.60 kWh, `Compressor energy` rose 0.28 kWh
and `Hot water energy` rose 3.87 kWh. The 0.01 kWh difference is consistent
with the counters' resolution. Adding hot-water heat to the heater's
electricity would count the same contribution twice. See `PROTOKOLL-170.md`
and the `heater_evidence` output of `diagnostics_v170.py` for the checks.

### Sub-unit counters

Bank 01 carries remainders for compressor heat (0371), additional heat
(0373) and hot water heat (0377) in watt-seconds modulo 36,000. In 4,511
intervals where electrical input and heat predicted different changes,
4,457 matched heat exactly and none matched electrical input. For hot
water, bit 0x20 in the output word at 0145 agreed with the heat credited
to that circuit in all 16,644 informative intervals with matching endpoint
flags. This is useful for checking the route during a transition.

The two second counters at 037b and 037c and the three heat remainders
are available only in the capture decoder. The whole counters in bank 05
are sampled separately. Combining them directly can introduce false
increases and decreases. Keep using the electrical input measurements
for energy accounting. See `subcounter_evidence` for the independent checks.

### Circulation command experiment

The candidate at 01:02c9 is part of the power reply. On this EX50 the
observed values 550 and 1000 distinguish hot water and space heating.
300 occurred only with zero production. The circuit mapping is specific
to this configuration and could fail if the two speeds were set equal.
This first experiment ran offline. The firmware test below adds checks
against the observed settings and the output word.

The `candidate_circulation` model in `allocation_audit_v170.py` applies
the same 45-second maximum sample age as `candidate_retain_pair`, the
model of the previous allocation rule. It requires positive frequency,
output and electrical input, plus a consistent total. It rejects missing
or unfamiliar commands and conflicts with a paired production profile.
Even during simultaneous operation only compressor input watts are
assigned. No heater consumption is added to that total.

| Capture | Compressor input | Unassigned with previous rule | Unassigned in experiment |
|---|---:|---:|---:|
| Oct 28 – Nov 4 | 101.422 kWh | 5.453 kWh | 0.030 kWh |
| Nov 28 – Dec 5 | 118.635 kWh | 10.443 kWh | 0.057 kWh |

This tests classification coverage. To check accuracy independently,
`energy_counters_v170.py` compares the pump's hot water heat counter
with two integrals of **thermal** power. The historical estimate uses
recent status codes. The new estimate uses total heat when 02c9 is
550, including heater-only operation. Neither is the HA compressor
electricity sensor.

| Capture | Power coverage | Counter | Recent status | Command | Comparable windows | Mean absolute error, status → command |
|---|---:|---:|---:|---:|---:|---:|
| Oct 28 – Nov 4 | 99.74% | 27.95 kWh | 26.86 kWh | 27.80 kWh | 37 | 34.2 → 9.0 Wh |
| Nov 28 – Dec 5 | 96.59% | 26.53 kWh | 26.28 kWh | 26.37 kWh | 35 | 12.9 → 7.4 Wh |

The kWh columns cover the whole capture between counter readings.
The errors use only matching half-hour windows with at least 98% power
coverage, no unrouted positive heat, and some hot water indicated by
at least one of the counter or the two estimates. Of these 72 windows,
35 improved, 32 tied within rounding and five got worse. Mean absolute
error fell from 23.8 to 8.2 Wh. Excluding the largest previous error
still gives 14.3 versus 8.2 Wh.

In that window on Oct 29 starting at 15:58:48 local time, the meter
increased 1.04 kWh. The two estimates gave 0.341 and 1.029 kWh. At
16:21:10 the pump status was `280c000010`, the output word was `303e`,
and the heater supplied 6 kW while compressor power was zero. The
historical heater routing hypothesis omitted 0C. The new estimate
counted that heat towards hot water. This example does not identify a
universal speed or prove the exact electrical split.

Both tools run offline on CRC-checked captures. No recording gaps are
backfilled beyond 45 seconds. Reuse the commands above and compare
`candidate_circulation` and `circulation_comparable` in the respective
JSON reports.

### EX50 allocation in ESPHome

`comfortzone-protocol170.yaml` enables `ex50_circuit_allocation`. The base
component defaults to false. The option only changes local reporting. To
restore the previous split, set the option to false in the device's
`comfortzone:` block.

* The readings at 00:033a, 00:033c and 00:03e8 must match 1000, 300 and
  550 respectively and be at most 90 seconds old. A change drops the
  evidence for the previous power sample. A missing setting or command
  falls back to the original status profiles.
* With a coherent, running compressor, use 01:02c9 from the **same reply**
  as the power sample. The expected values are 1000 for heating and 550
  for water. A conflicting paired status or hot water output bit within
  two seconds blocks allocation. Unexpected commands also block it.
  Stopped compressors contribute zero even with the heater running.
  Power expires after 45 seconds. COP still needs a production profile.
* `Compressor electricity allocation` reports `circuit_heating`,
  `circuit_hot_water`, `profile_heating`, `profile_hot_water`, `stopped`,
  `conflict`, `unassigned` or `unknown`. `Circulation command candidate`
  shows the possible command in percent. Physical pump speed is unverified.

`tests/allocation_replay.h` replays the same frames through both C++
classifiers and the one-second ESPHome power observer. The Python experiment
above uses continuous intervals, so the two totals differ slightly.

| Capture | Compressor input | Previous unassigned | New unassigned | Heating | Hot water |
|---|---:|---:|---:|---:|---:|
| Oct 28 – Nov 4 | 101.361 kWh | 5.530 kWh | 0.032 kWh | 91.433 kWh | 9.895 kWh |
| Nov 28 – Dec 5 | 118.554 kWh | 10.557 kWh | 0.063 kWh | 108.349 kWh | 10.143 kWh |

This measures how much electricity can be classified. It does not show
energy savings. In HA, `Total Daily Input Energy` remains compressor
electricity in Wh. The heating and water readings are children of that
total. The difference is unassigned compressor electricity. Track
`Additional energy` separately in kWh. Installation leaves earlier
statistics intact and cannot recover readings missed during outages.
