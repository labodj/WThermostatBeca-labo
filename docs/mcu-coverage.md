# MCU protocol coverage

The [data point table](../Configuration.md#what-the-controller-reports-over-serial) describes the user controls. This page records what the ESP has actually seen on the UART. Identify a message by its **direction, command, product, data point ID and wire type**. In particular, a BHT boolean at `0x68` and a BAC raw program at `0x68` have unrelated meanings.

## What was observed

The archived BHT recordings cover three units with product ID `IAYz2WK1th0cMLmL`, MCU version `1.0.0`. Each unit reported all ten data points in the [matching product schema](https://github.com/tuya-cloudcutter/tuya-cloudcutter.github.io/blob/master/devices/tuya-generic-bht-002gb-wifi-thermostat.json). The recordings count bytes read by the ESP driver. They cannot establish electrical signal quality or rule out undocumented commands.

| Recording | Direction | Bytes | Valid frames |
| --- | --- | ---: | ---: |
| Boot and two resyncs on each unit | MCU → ESP | 5,991 | 375 |
| Panel tests on one unit | MCU → ESP | 183,209 | 12,290 |
| Same panel tests | ESP → MCU | 2,634 | 344 |

| Command | Firmware behavior | BHT evidence |
| --- | --- | --- |
| `0x00` | Send a heartbeat. A first heartbeat from the MCU restarts initialization. | Both directions |
| `0x01`, `0x02` | Ask for the product and working mode. Some models skip the second reply. | Both directions |
| `0x03` | Send the network state and accept an acknowledgment. | Both directions |
| `0x04`, `0x05` | Acknowledge a configuration request and start local recovery. | `0x04` observed in both directions. `0x05` simulated |
| `0x06` | Write one or more data points. | Power, setpoint, schedule mode, lock and weekly program sent. ECO tested in the native suite |
| `0x07`, `0x08` | Parse typed reports and request current values. | All ten data points received. Combined reports tested in simulation |
| `0x0c` | Return seven bytes containing a success flag and UTC through seconds, independent of workweek settings. | Simulated |
| `0x1c` | Return eight bytes including the local weekday. Apply the configured workweek shift. | Twelve local time transmissions. Explicit MCU requests simulated |

Only valid heartbeats and accepted state reports refresh the 60-second MCU timeout. A serial echo can have a correct checksum. It cannot confirm that the panel is responding. An invalid frame length or checksum can leave a one- or two-byte header prefix for the next frame. The receiver abandons a partial frame after an idle gap of more than one second.

The ESP sends time only when its clock is valid. The local-time workaround for panels that round early seconds applies only to `0x1c`. With a wired relay input, the ESP preserves the reading from the selected GPIO. Without one, heating and cooling use separate hysteresis so changing direction in the deadband cannot activate the opposite mode.

The [Tuya serial protocol](https://developer.tuya.com/en/docs/iot/serial-port-protocol?id=Kaabj8xagrchw) describes other services such as MCU upgrades and cloud extensions. These recordings provide no evidence that the thermostat needs them. For BAC, the [published examples](https://github.com/klausahrenberg/WThermostatBeca/issues/1#issuecomment-488564434) include three mode commands and two weekly program commands. BAC behavior still needs validation with a physical fan coil.

## Reproduce the checks

After [setting up the native tests](../tests/README.md), run the following from the repository root.

```sh
CXX="g++ -m32" python -m pytest -q tests/test_mcu_protocol.py tests/test_mcu_startup.py \
  tests/test_temperature_commands.py tests/test_schedules.py tests/test_clock.py \
  tests/test_documented_timezones.py tests/test_panel_uart_capture.py \
  tests/test_uart_capture.py tests/test_resync.py
```

The suite replays synthetic reports for all ten BHT data points in eight chunk sizes. It mutates and truncates the byte stream 100,000 times with a fixed seed and checks parser bounds and recovery after an idle gap across timer rollover. It also checks the configured relay pin for every combination of option bits on both profiles. Private recordings are unnecessary.

For a different revision, [record both directions](../Configuration.md#capture-uart-on-an-installed-thermostat) and decode each contiguous segment separately. Record the panel setting before and after each change. A repeated correlation is useful evidence for a diagnostic. A writable control also needs a verified write format and confirmation from the panel.
