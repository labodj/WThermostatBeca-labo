# MCU protocol coverage

Three BHT panels reporting product `IAYz2WK1th0cMLmL` and MCU version `1.0.0` each sent **all ten data points** in the [matching schema](https://github.com/tuya-cloudcutter/tuya-cloudcutter.github.io/blob/master/devices/tuya-generic-bht-002gb-wifi-thermostat.json). The archive contains 13,009 valid frames. These are bytes seen by the ESP driver. A complete match to this schema cannot establish electrical signal quality, prove the existence of other installer commands or qualify a different product.

For an unfamiliar frame, match **product, direction, command, DP number, type and length**. For example, `0x68` can mean a one-byte BHT flag or an entire BAC program. See [panel settings and controls](../Configuration.md#what-the-controller-reports-over-serial) for the UI equivalents.

## BHT recordings

| Recording | Sender | Bytes | Valid frames |
| --- | --- | ---: | ---: |
| Boot and two resyncs on each of three units | MCU | 5,991 | 375 |
| Panel tests on one of those units | MCU | 183,209 | 12,290 |
| Same panel tests | ESP | 2,634 | 344 |

### Command frames

Lengths exclude the six-byte header and trailing checksum. The last two columns give **payload bytes × frames** recorded in each direction. All observed ESP frames used version `00` and the panels used `01`. The decoder also accepts `03`. Counts differ because three startup captures are receive-only. A dash means no example in these recordings.

| Command | Purpose | ESP → MCU | MCU → ESP |
| --- | --- | ---: | ---: |
| `0x00` | Heartbeat. A panel reply of 0 restarts initialization | 0 × 259 | 1 × 268 |
| `0x01` | Product query and ID | 0 × 16 | 21 × 25 |
| `0x02` | Working mode. The reply is optional | 0 × 16 | 0 × 25 |
| `0x03` | Network status and acknowledgment | 1 × 8 | 0 × 20 |
| `0x04` | Acknowledge a panel request for local setup | 0 × 1 | 0 × 1 |
| `0x05` | Alternate setup request, 1 byte (0 or 1), empty acknowledgment tested in simulation | — | — |
| `0x06` | Write a data point | 5 × 8, 8 × 3, 58 × 1 | — |
| `0x07` | Typed state reports | — | 5 × 302, 8 × 11,983, 58 × 41 |
| `0x08` | Query all data points | 0 × 20 | — |
| `0x0c` | Simulated empty request and 7-byte UTC response | — | — |
| `0x1c` | Local time including offset-adjusted weekday. Explicit empty request simulated | 8 × 12 | — |

The ESP supplies time only after its clock is valid. The workaround for panels rounding early seconds applies only to local time. No workweek adjustment is made to UTC. The [Tuya serial protocol](https://developer.tuya.com/en/docs/iot/serial-port-protocol?id=Kaabj8xagrchw) describes other services such as MCU upgrades. There is no evidence for enabling those on these thermostats.

### Data points

Each unit starts with a one-byte DP, a one-byte type and a big-endian two-byte length. The length here counts value bytes only. All recorded frames carried at most one unit. Combined reports are tested separately.

| DP | Wire type | Bytes | Function | `06` writes | `07` reports |
| --- | --- | ---: | --- | ---: | ---: |
| `01` | `01` boolean | 1 | Power | 4 | 89 |
| `02` | `02` value | 4 | Manual setpoint | 3 | 3,575 |
| `03` | `02` value | 4 | Active sensor temperature | — | 4,204 |
| `04` | `04` enum | 1 | Schedule (0), manual (1) | 2 | 67 |
| `05` | `01` boolean | 1 | ECO. Write tested in simulation | — | 39 |
| `06` | `01` boolean | 1 | Keypad lock | 2 | 37 |
| `65` | `00` raw | 54 | Three groups of six periods, each stored as minute, hour, setpoint | 1 | 41 |
| `66` | `02` value | 4 | Floor temperature, optional | — | 4,204 |
| `67` | `04` enum | 1 | Sensor setting, diagnostic only | — | 35 |
| `68` | `01` boolean | 1 | Floor feature flag, diagnostic only | — | 35 |

Four ECO-on reports and 35 ECO-off reports carry a flag. None carries an ECO setpoint. The effective target is unknown while ECO is active. The ESP retains the previous manual target for later use. On a BHT-6000 Round, panel option 4 produced the same `67`/`68` pair for `AL` and `Ou`. Neither flag proves a probe is attached. See the [panel observations](../Configuration.md#what-the-controller-reports-over-serial).

For this product the raw active-sensor limits are 0–100 and the floor limits are 0–198. The captures include 103 out-of-range active readings and 2,004 out-of-range floor readings. During an external-input test without a probe the panel reported 138 on DP `03`. At half-degree precision that would appear as 69 °C. The firmware now returns `null` for an out-of-range reading while retaining raw diagnostics in **Information**. A value inside the limits can still be wrong. Check the physical probe and select floor monitoring only where fitted. Other products may use different scales or signed values.

## BAC and unrecognized revisions

There is no physical BAC trace in this archive. The [published BAC examples](https://github.com/klausahrenberg/WThermostatBeca/issues/1#issuecomment-488564434) include three mode commands and two programs. Native and Home Assistant tests exercise a simulated fan coil.

| BAC DP | Type and value bytes | Direction and command | Function | Evidence |
| --- | --- | --- | --- | --- |
| `01`, `05`, `06` | `01` × 1 | ESP `06`, MCU `07` | Power, ECO, lock | Simulation |
| `02` | `02` × 4 | ESP `06`, MCU `07` | Manual setpoint | Simulation |
| `03` | `02` × 4 | MCU `07` | Room temperature | Simulation |
| `04` | `04` × 1 | ESP `06`, MCU `07` | Schedule or manual | Simulation |
| `66` | `04` × 1 | ESP `06`, MCU `07` | Cool (0), heat (1), fan only (2) | Published examples and simulation |
| `67` | `04` × 1 | ESP `06`, MCU `07` | Auto (0), high (1), medium (2), low (3) | Simulation |
| `68` | `00` × 54 | ESP `06`, MCU `07` | Weekly program | Published examples and simulation |

The known BHT uses `65` for its program. For other revisions the first valid program at `65` or `68` establishes the ID until resynchronization. A later report at a different ID cannot silently redirect program writes. A single physical BAC relay input can prove that its own output is active. With that input low and a different output selected the action is unknown. Estimated activity uses separate heating and cooling hysteresis.

## Confirmation and recovery

- Only valid heartbeats and accepted state reports refresh the 60-second MCU timeout. On restart the ESP waits for all required reports. The weekly program can arrive later.
- The receiver checks the checksum and unit boundaries before applying a report. A bad envelope can contain complete frames or a partial header. The receiver recovers aligned frames, abandons stale fragments after a one-second idle gap and suppresses setup requests recovered from corrupted framing.
- A complete write begins a wait for a matching DP and type. The panel value wins even when it differs from the request. The protocol provides no transaction ID. An ambiguous duplicate or missing report triggers a read after 1.5 seconds, then reinitialization after another 3 seconds without confirmation. A short control write also starts resynchronization. The ESP never replays the uncertain write.

## Reproduce the checks

After [setting up the native tests](../tests/README.md), run the following from the repository root.

```sh
CXX="g++ -m32" python -m pytest -q tests/test_mcu_protocol.py tests/test_mcu_startup.py \
  tests/test_temperature_commands.py tests/test_schedules.py tests/test_clock.py \
  tests/test_documented_timezones.py tests/test_panel_uart_capture.py \
  tests/test_uart_capture.py tests/test_resync.py tests/test_firmware_loop.py
```

The suite replays synthetic reports for all ten BHT data points in eight chunk sizes. It mutates and truncates the byte stream 100,000 times with a fixed seed and checks parser bounds and recovery after an idle gap across timer rollover. It also checks the configured relay pin for every combination of option bits on both profiles. Private recordings are unnecessary.

With access to local recordings, compare each contiguous segment against the independent decoder and the C++ receiver. Feed the two directions separately. The tool reports counts and product IDs without opening a serial port.

```sh
CXX="g++ -m32" python tests/replay_uart.py --check-state --from-mcu boot.bin panel-rx.bin --from-esp panel-tx.bin
```

For the known half-degree BHT, `--check-state` also feeds individual `07` units to the initialized thermostat in the native harness. An independent reference checks the emitted properties, every program field and both Info flags. The archive yielded 12,326 checked units, including all 41 program reports. This pass holds the clock at Monday noon, the heating input low and floor reporting enabled so both temperature channels are observable. The captured UART bytes cannot establish the original GPIO levels or the timing of heating cycles. Omit the option for byte-stream checks alone.

For a different revision, [record both directions](../Configuration.md#capture-uart-on-an-installed-thermostat) and decode each contiguous segment separately. Record the panel setting before and after each change. A repeated correlation is useful evidence for a diagnostic. A writable control also needs a verified write format and confirmation from the panel.
