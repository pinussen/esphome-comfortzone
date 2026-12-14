# ComfortZone EX50 for ESPHome

ESP32/RS485 integration with asynchronous writes and protocol-170 decoding.
The protocol library originated with [qix67](https://github.com/qix67/comfortzone_heatpump);
this project builds the [pinussen fork](https://github.com/pinussen/comfortzone_heatpump).
The ESPHome integration originated with [vinnyspb](https://github.com/vinnyspb/esphome-comfortzone).

The current work is on **`feature/ex50-register-controls` in both repositories**.
Use the same branch for the package and external component. Loading a package
from one branch and its component from `main` can silently select older code.

[CODE-REVIEW.md](CODE-REVIEW.md) covers the code audit, EX50 manual/menu selection,
new entities and remaining uncertainties. [PROTOKOLL-170.md](PROTOKOLL-170.md)
documents the captured register evidence. [DIAGNOSTIK.md](DIAGNOSTIK.md) records
hardware diagnosis, deployment and live write tests.

[PROTOKOLL-PLAN.md](PROTOKOLL-PLAN.md) sets out the staged migration to a shared
register schema, generic decoding/writing and systematic capture analysis.

[ENERGI-170.md](ENERGI-170.md) distinguishes electrical input from accumulated
heat counters. In protocol 170, `Compressor energy` follows **heat output**, not
electricity; `Hot water energy` also appears to include delivered heater heat.
Do not substitute either for the daily electrical input sensors in HA Energy.

## What is supported

- Heating and hot-water climate entities, temperatures, powers and cumulative counters.
- Protocol 170 decodes fields by bank and byte address, including short and overlapping replies.
  Truncated fields and replies from another pump are not combined with old buffer contents.
- Actual compressor frequency uses panel-checked register `01:02e9`; the old
  `01:02d5` could retain a heating request during hot water production or a stop.
- Optional `comfortzone-protocol170.yaml` adds ventilation and water priority,
  heating curve, extra hot water, fireplace, clock synchronization, the pump
  journal and operating diagnostics.
- A single asynchronous write at a time: up to 15 seconds waiting for a safe bus gap,
  then 200 ms for acknowledgement. Values are not confirmed merely because a request
  was queued. No automatic resend after a missing acknowledgement.
- Protocol 2.50 exposes the HA actions `set_holiday_days` (0 disables holiday
  reduction, 1–365 sets its duration) and `set_heating_curve` (0.0–25.5).
  The holiday register was identified on an EX35. [Upstream library evidence](https://github.com/qix67/comfortzone_heatpump/pull/21)
- On protocols with a mapped TE3 calibration register, a successful manual
  sensor-3 write updates the stored indoor offset used by subsequent overrides.
  Protocol 1.70 has no verified write address for this calibration.
- Bounded UDP frame/raw-UART diagnostics and offline PCAP analysis.

The user confirmed that the change from 32 to 29.1 °C was made deliberately in
Home Assistant. The later 29.1 °C readbacks therefore confirm that HA control
worked; they are not evidence of the pump reverting the setting.
Observed normal heating/hot-water profiles provide mode, allocated input
power and CoP when paired with fresh, complete measurements. Defrost has
its own indicator. The EX50 package can also allocate compressor electricity
when the heater runs at the same time. It keeps heater energy separate and
leaves uncertain intervals unallocated. See [the circuit checks and replay
results](ENERGI-170.md#ex50-allocation-in-esphome). Set
`ex50_circuit_allocation: false` under `comfortzone:` in the device YAML
to use only the status profiles.
See [PROTOKOLL-170.md](PROTOKOLL-170.md) for evidence and coverage limitations.

## Reading the EX50 diagnostics

| Home Assistant entity | Meaning |
| --- | --- |
| Last pump alarm / code / time | Most recent alarm raised in the 30-entry journal. The pump clock supplies the displayed local time. Unknown types retain their hex code. |
| Last pump event | Newest record including events after an alarm. The two bytes are event kind and type. |
| Pump event log fresh | Two complete reads confirmed the journal. All 422 bytes must be reconfirmed at least every three minutes. A new cursor invalidates the live indication until reconfirmed. |
| Circulation command candidate | Possible control signal in percent. Physical speed and flow remain unverified. |
| Compressor electricity allocation | Circuit, status profile, stopped, conflict or missing evidence for the split. See the [electricity accounting notes](ENERGI-170.md#ex50-allocation-in-esphome). |
| Suspected compressor alarm stop | High gas pressure or inverter alarm as newest event, matching stop profile, fireplace off and coherent stopped compressor. An unavailable value means insufficient evidence. |
| Defrost phase | EX50 diagnostic values are `inactive`, `ramp_down` (probable preparation), `defrost`, `countdown`, or `unknown`. Use the separate Defrost enabled flag for the actual status. |
| EX50 defrost start estimate | Optional [Home Assistant template](home-assistant-dashboard/ex50-defrost-outlook.yaml). Enable Compressor run timer and adapt the entity IDs. The estimate uses the last five minutes of the run timer and a frequency-dependent delay when TE7 is at or below −5 °C. For display only. |
| Defrost threshold estimate | Estimated TE7 threshold in °C. With a 999 sentinel and nonpositive TE7, use the TE3 estimate only within the observed 23.6–25.2 °C range. |
| Defrost time remaining / Defrost estimated end | Only during the final, confirmed 1–110 seconds. The estimated local time needs SNTP. Outside the countdown these are unknown. The compressor may restart later. |
| Defrost starts today | Observed off-to-on transitions since local midnight. A restart during an active cycle or a gap can miss a start. |
| Heater power during defrost / Daily heater energy during defrost | Watts and observed Wh while defrost status is active. Already included in the heater total. Do not add these to the Energy dashboard total or interpret them as avoidable consumption. |
| Electric heater only | Positive heater power while the compressor is stopped. This is common during normal defrost and boost. |
| Electric heater stage mask | A text cross-check against the additional power sensor for the 6 kW EX50. Exclude it from energy sums. |
| Electric heater destination estimate | `heating`, `hot_water`, `off` or `unknown`. Active estimates require agreement between the output word, water demand and power. This leaves the electrical totals unchanged. |
| Electric heater stage 1–4 starts (candidate) | Optional cumulative output activation counts from the long bank 05 read. Disabled by default. These do not measure energy or verify relay movement. |
| Hot water demand / Hot water compressor request | Can differ while the heater supplies hot water. Either may remain active during defrost. |
| Hot water output flag / Compressor output flag | Control outputs sampled independently of demand. They can lag a request or precede a change in measured power. They cannot verify mechanical operation. |
| Fireplace time remaining | Last remaining seconds reported by the controller. Updates arrive at the pump polling rate. |
| Scheduled hot water boost start | A short pulse observed at the start of weekly boost. It cannot certify the outcome of the cycle. |
| Flow before room correction / Flow room correction | The two contributions to Target flow water temperature on the observed Out & In installation. |

Historical entries remain visible during silence. Use the live stop indicator
for fault triage and confirm on the panel. No alarm is reset automatically.
The optional package also exposes pressure estimates, hot water and compressor
timers, the cold weather flag and settings. Some less common diagnostics are
disabled by default. Values labelled **candidate** need a panel comparison.
Alarm type `0x12` is labelled **Filter change (probable)** pending confirmation on a 1.70 panel.

## Home Assistant controls (protocol 170)

Include `comfortzone-protocol170.yaml` alongside the main package to expose:

| Control | HA entity | Notes |
| --- | --- | --- |
| Heating and hot-water target | Two climate entities in the main package | Pump-confirmed writes |
| Ventilation mode | Select: Low / Normal / High | Existing fan command |
| Heating curve | Number, 1–10 | Readback updates the value |
| Hot water priority | Select with Low, Normal and High | Read back from the pump |
| Extra hot water | Start / Stop buttons | Extra hot water setting shows the boost request |
| Fireplace mode | Start / Stop buttons | Fireplace mode active shows the panel flag |
| Pump time | Synchronize pump time button | Uses `sntp_time` and its configured local timezone; verifies a later full clock reply |

Time synchronization is manual by default. It writes
hour/minute only, with approximately one-minute precision; seconds are not mapped.
It requires a synchronized ESPHome time source, a recent pump clock reading and
a matching calendar date. Set a wrong date on the pump first. Automatic daylight
saving is not changed. The operation stops on failure without resending an
ambiguous write. `Last pump write result` reports progress and readback confirmation.

For daily synchronization, also include `comfortzone-clock-auto.yaml`. This adds
an **Automatic pump time sync** switch to HA (enabled initially, with its state
saved across restarts). At 04:10 in the configured SNTP timezone, the ESP32 invokes
the same verified sequence as the manual button, independently of HA. The time
is after the daylight-saving transition in Europe/Stockholm. There is no immediate
boot sync or catch-up after a missed schedule; a failed or busy attempt is reported
in `Last pump write result` and the next automatic attempt is the following day.
Date and seconds remain unchanged. The HA example includes this optional package.
The package also exposes **Last successful pump time sync**, saved across restarts
once a manual or scheduled synchronization has been verified. This records success,
not merely an attempted write. It disables the API's no-client reboot timer so
HA being offline does not itself reboot the standalone scheduler; see ESPHome's
[API reboot_timeout](https://esphome.io/components/api/#configuration-variables).
Wi-Fi recovery settings are unchanged.
Scheduling uses ESPHome's [on_time automation](https://esphome.io/components/time/#on_time-trigger).

Add this entry under `packages:` in an existing HA Device Builder YAML:

```yaml
  clock_auto: github://pinussen/esphome-comfortzone/comfortzone-clock-auto.yaml@feature/ex50-register-controls
```

Live validation on 2026-10-25 confirmed installation and all five buttons in the
device API. Hour and minute writes were both acknowledged and confirmed by an
independent clock reply. After correcting idle detection and a timer epoch
mismatch, synchronization left the pump approximately five seconds ahead.
Fireplace activation was not exercised during this deployment.

For installations where the receive adapter produces zero bytes between pump
messages, the experimental `comfortzone: {zero_byte_idle: true}` option treats
a zero-only suffix after a valid pump reply as idle. It defaults to false and
requires 40 ms without nonzero bytes. An isolated `0x40` among the observed
idle zeros restarts that timer; other nonzero bytes revoke the exception
until the next valid pump reply. Partial messages still block transmission. This explicitly assumes the
zeros are idle filler; it does not prove the electrical bus is undriven.

The live EX50 test build enables this option. To retain it when building from
Home Assistant, merge this into the device YAML (with the updated component):

```yaml
comfortzone:
  zero_byte_idle: true
```

The library also contains older-version methods for date, display brightness,
automatic daylight saving and sensor calibration. Their write registers are not
mapped for 170, so they are not advertised as functioning HA controls. Diagnostic
bus-test API actions are not pump settings and are not added as everyday buttons.

## Configuration

A complete HA Device Builder configuration is in
[comfortzone-ha.yaml.example](comfortzone-ha.yaml.example). Keep the existing
secrets used by the installed device. The example uses only published GitHub
packages and components, without a local library checkout.

Tested with ESPHome 2026.10.0, ESP-IDF 5.5.6 and ESP32 `wemos_d1_mini32`.
The repaired installation uses **TX26, RX16, DE+/RE21**. Pin selection must match
the actual wiring; its former GPIO17 was found stuck high.

```yaml
substitutions:
  tx_pin: "26"
  rx_pin: "16"
  re_de_pin: "21"
  comfortzone_protocol_version: "170"
  git_branch: "feature/ex50-register-controls"

packages:
  comfortzone_package: github://pinussen/esphome-comfortzone/comfortzone-package.yaml@feature/ex50-register-controls
  protocol170: github://pinussen/esphome-comfortzone/comfortzone-protocol170.yaml@feature/ex50-register-controls

esphome:
  name: comfortzone

esp32:
  board: wemos_d1_mini32
  framework:
    type: esp-idf

logger:
  level: INFO

api:
  encryption:
    key: !secret api_key
  custom_services: true

ota:
  - platform: esphome
    password: !secret ota_password

wifi:
  ssid: !secret wifi_ssid
  password: !secret wifi_password

uart:
  id: uart_bus
  rx_full_threshold: 1
  rx_pin:
    number: ${rx_pin}
    mode:
      input: true
      pullup: true

comfortzone:
  detect_idle_break: true
```

`detect_idle_break` is installation-specific and defaults to false. It handles
this adapter's low RX line and spurious zero bytes between frames using physical
GPIO edge timing. It is not permission to transmit through arbitrary traffic.
`controller_address` defaults to `0x45726963` (“Eric”), the address used in the
successful GPIO26 tests.

For local development, `comfortzone-tx26-test.yaml` includes the recovery and
protocol-170 packages directly from this checkout and reads `secrets.yaml`.
`comfortzone-recovery.yaml` alone retains the earlier TX17 diagnostic setup.

```sh
esphome compile comfortzone-tx26-test.yaml
esphome upload comfortzone-tx26-test.yaml --device DEVICE_IP
esphome logs comfortzone-tx26-test.yaml --device DEVICE_IP
```

## Library and builds

The compiled C++ library is **vendored**, not fetched from the sibling checkout.
Its exact source commit and SHA256 hashes are in
`components/comfortzone/third_party/comfortzone_heatpump.lock.json`.
The library declares its own pinned FastCRC dependency so native ESP-IDF can
resolve `FastCRC.h`. ESPHome links the vendor directory directly to avoid stale
local library copies. `git_commit_hash` is not a library selector in this setup.

```sh
python3 scripts/sync_library.py --check
# After committing library changes in the sibling repository:
python3 scripts/sync_library.py --import-from ../comfortzone_heatpump
```

## Verification and protocol work

```sh
python3 tests/run_host_tests.py --fastcrc /path/to/FastCRC
python3 tests/run_host_tests.py --fastcrc /path/to/FastCRC --protocol 180
python3 -m unittest discover -s tests -p 'test_*.py'
python3 pcap_decode_v170.py capture.pcap --output decoded.json
python3 diagnostics_v170.py first.pcap second.pcap > checks.json
python3 defrost_v170.py first.pcap second.pcap > defrost.json
```

The host runner supports protocols 160/170/180/221/250 and optional PCAP paths.
It compiles the real C++ decoder with a fake UART/clock under ASan/UBSan.
Use `diagnostics_v170.py` for long captures. It streams the data, groups by
file and endpoints, checks the observed relationships and reports the latest
complete journal read. Its counts are samples. The firmware additionally
requires two matching reads before publishing the journal.
Tests and example configs contain no Wi-Fi/API credentials and do not contact a pump.
See [CONTRIBUTING.md](CONTRIBUTING.md) for the two-repository workflow and captures.


## Follow-up tools and price control

`register_coverage_v170.py capture.pcap --output coverage.json` inventories observed
register addresses, scalar-schema coverage and changing bytes. It keeps devices
and banks separate and does not name undocumented values. See PROTOKOLL-170.md
for evidence including the hot water priority panel test.

`traffic_report_v170.py capture.pcap --output traffic.json` summarizes unchanged
replies, receipt intervals, capture gaps and raw status transitions. Historical
captures can contain more bytes than fit on the serial bus in their timestamped
duration; do not treat their UDP packet rate as the physical polling rate.
[PASSIV-INSAMLING.md](PASSIV-INSAMLING.md) documents the bounded, reconnecting
24-hour collector, its local output and the archive comparison.

`status_profiles_v170.py capture.pcap --output profiles.json` groups complete
status/power observations, excludes stale pairs from numeric ranges and retains
original example frames. It does not infer physical mode names from correlation.

Protocol 170 measured input power now expires after 15 seconds without a complete
power snapshot. All three daily input-energy integrators exclude unknown periods;
they report observed energy and do not estimate energy lost during outages.
The RS485 log separates read requests, read replies, writes and unhandled replies;
“unhandled” is not a count of unique unknown registers.

A configurable HA blueprint for price-triggered heating setback is prepared in
[HA-PRISSTYRNING.md](HA-PRISSTYRNING.md). It requires explicit comfort values and
an expensive-electricity signal. It has not been deployed to HA.
