# Firmware regression tests

Tests compile production headers or extract methods from the current source.
They use small host substitutes for Arduino, EEPROM, networking and the MCU;
they do not connect to thermostats. AddressSanitizer and UndefinedBehaviorSanitizer
check native C++ runs. Integration tests use the pinned transport sources.

Install the development requirements and PlatformIO dependencies first, as in
the project README. The parallel runner uses `requirements-native-test.txt`.
Run the full suite with 32-bit pointers and `long`:

```sh
CXX="g++ -m32" python -m pytest -n auto --maxprocesses=4 --dist=loadfile -q tests
```

This command requires multilib C++ libraries on a 64-bit Linux host.
The [build workflow](../.github/workflows/build.yml) installs only the two Git
libraries from `platformio.ini` for the native job. The firmware job also runs
selected tests in parallel on 64-bit Linux for integer limits, timer rollover,
storage layout, parsers and transport sizes. Both jobs keep source line numbers
in sanitizer reports. Browser, Python tool and simulated power-cut tests run
once. To run every case on the default host ABI, use
`python -m unittest discover -s tests -v`.

The native compiler helper enables assertions even when `CXX` contains `-DNDEBUG`. The UI tests render both heating-only and fan-coil profiles with the same optional-property layout used on the device. The transport tests check the copy flag when the source buffer belongs to the HTTP response.

| Area | Tests |
| --- | --- |
| MCU startup, UART and control | `test_mcu_*`, `test_temperature_commands.py`, `test_resync.py` |
| Clock and schedules | `test_clock.py`, `test_documented_timezones.py`, `test_schedules.py` |
| Properties, parsing and serialization | `test_properties.py`, `test_parsers.py`, `test_json_output.py`, `test_runtime_contracts.py` |
| Storage, power loss and migration | `test_resilience.py`, `test_settings_failures.py`, `test_storage_layout.py`, `test_network_strings.py` |
| Wi-Fi and recovery | `test_wifi_bssid.py`, `test_bssid_runtime.py`, `test_network_recovery.py` |
| MQTT and discovery | `test_mqtt_delivery.py`, `test_homeassistant.py` |
| HTTP, authentication and UI | `test_http_requests.py`, `test_digest_auth.py`, `test_optional_auth.py`, `test_web*`, `test_page_response.py`, `test_html_reserve.py` |
| TCP dependency contracts | `test_async_transport.py`, `test_tcp_abort.py` |
| Build and development tools | `test_build_tools.py`, `test_analysis_tool.py`, `test_upload.py`, `test_argument_roles.py` |

`native_support.py` owns extraction and compilation helpers; `native/` contains
host API substitutes and reusable C++ cases. `render_ui.py` compiles the page
builders once per compiler and version in each worker. Each scenario
executes the resulting binary with a fresh heap and device state. For a focused run, use discovery with
`-p test_clock.py`, for example.

`homeassistant_schema.py` is a separate integration suite. Run it with the
isolated environment and pinned requirements described in the project README.
It validates 186 emitted configurations against the official climate, switch
and sensor schemas. It also checks the discovery topic, availability, templates
and unrecognized fields. Change the fixtures and expected count together when
adding profiles. [MCU coverage and replay instructions](../docs/mcu-coverage.md)
distinguish recorded frames from simulated cases.

Clock tests compare the ESP calendar conversion with UTC at both ends of every
representable day through February 2106. MCU tests check complete UTC and local
serial frames across a Sunday/Monday year boundary, including schedule offsets.
MQTT tests exercise buffer overflow, retry pacing across the millisecond counter
rollover, and delivery to a second device while the first is waiting. The
retry test also advances one instance through 3,653 simulated days. Each
day includes a rejected login, 30 Wi-Fi interruptions, a broker failure and
recovery. The 32-bit run crosses 73 millisecond counter rollovers. The test
skips idle time and makes no measurement of hardware lifetime.

The flash simulator interrupts sector erasure, payload writes and the final
record header at each byte boundary. A second sequence carries the same flash
contents through 3,653 attempted changes, injecting a write limit in six of
every seven attempts. Each reboot must recover a complete image. Reading it
or saving the same values again must leave the erase count unchanged.
The suite also flips individual bits in both payloads and headers, checks
generation rollover and simulates failures during verification reads.

The HTTP suite splits gzip size trailers across chunks, drops connections
before the final request callback and checks that an exact-capacity upload
cannot be committed on disconnect. The CLI suite checks raw and compressed
images locally before testing uploads against a loopback HTTP server. These
tests stop at the handoff to the bootloader. They cannot establish recovery
from power loss while it copies the binary.

Run `python pio/analyze.py` after the builds finish. A concurrent PlatformIO
build with different configuration can clear generated headers during
analysis. Inspect the per-environment logs under `build_output/validation/static/`
for findings, even when all analyzers finish successfully.
