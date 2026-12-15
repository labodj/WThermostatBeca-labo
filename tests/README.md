# Firmware regression tests

Run commands from the repository root. Start with the [local build instructions](../README.md#build-and-test) to install the compiler, npm packages and pinned PlatformIO dependencies. These checks do not need a thermostat or access to a home network.

## Native checks

Use the development Python environment with `requirements-native-test.txt`. Linux x86-64 needs multilib C++ libraries for the first command and the system time zone database for the Rome tests.

```sh
CXX="g++ -m32" python -m pytest -n auto --maxprocesses=4 --dist=loadfile -q tests
CXX="g++" python -m pytest -n auto --maxprocesses=4 --dist=loadfile -q tests
python -m pytest -q tests/test_firmware_loop.py
WTHERMOSTAT_EXTENDED=1 CXX="g++ -m32" python -m pytest -q tests/test_firmware_loop.py
```

The standard command-order test tries both orders of each pair of control values in its BHT and BAC fixtures. `WTHERMOSTAT_EXTENDED=1` adds every permutation of three fields and reproducible samples of four to ten fields, starting in seven different states. It compares final state and the set of outbound data points, and fails on duplicate writes. Each batch resets the simulated controls between examples.

The [build workflow](../.github/workflows/build.yml) runs the full 32-bit suite and a 64-bit subset. `native_support.py` compiles production headers and selected methods with assertions, AddressSanitizer and UndefinedBehaviorSanitizer. `native/` supplies small host substitutes. `test_firmware_loop.py` routes commands through the thermostat, captures UART writes and feeds back panel reports. It tests confirmed properties, reordered or conflicting commands, panel restart and GPIO feedback. The HTTP transport tests use the pinned libraries.

| Area | Tests |
| --- | --- |
| MCU startup, UART and control | `test_mcu_*`, `test_firmware_loop.py`, `test_temperature_commands.py`, `test_resync.py` |
| Clock and schedules | `test_clock.py`, `test_documented_timezones.py`, `test_schedules.py` |
| Properties, parsing and serialization | `test_properties.py`, `test_parsers.py`, `test_json_output.py`, `test_runtime_contracts.py` |
| Storage, power loss and migration | `test_resilience.py`, `test_settings_failures.py`, `test_storage_layout.py`, `test_network_strings.py` |
| Wi-Fi and recovery | `test_wifi_bssid.py`, `test_bssid_runtime.py`, `test_network_recovery.py` |
| MQTT and discovery | `test_mqtt_delivery.py`, `test_homeassistant.py` |
| HTTP, authentication and UI | `test_http_requests.py`, `test_digest_auth.py`, `test_optional_auth.py`, `test_web*`, `test_page_response.py`, `test_html_reserve.py` |
| TCP dependency contracts | `test_async_transport.py`, `test_tcp_abort.py` |
| Build and development tools | `test_build_tools.py`, `test_analysis_tool.py`, `test_upload.py`, `test_argument_roles.py` |

## Long runs and interrupted writes

- `test_clock.py` checks both ends of each representable UTC day through February 2106. A second test compares every minute from 15 December 2026 up to 15 December 2038 with `Europe/Rome`. That covers 24 seasonal changes and 88 wraps of the 32-bit millisecond counter. UART tests check UTC and local time frames across a Sunday/Monday year boundary.
- `test_resilience.py` exercises rejected logins, retry intervals and Wi-Fi interruptions over 3,653 simulated days. A separate combined run uses `native/endurance.cpp` to interleave DHCP, BSSID recovery, DNS/TCP failures, login rejection, broker recovery, missing ping responses and UART traffic. These simulations advance a virtual clock and skip idle time. They do not measure physical endurance or real-time scheduling.
- The flash simulator cuts sector erasure, payload and header writes at individual byte boundaries. It carries storage across repeated boots, injects read errors and flips individual bits. The network migration test interrupts two consecutive saves at 73 distinct positions per boot. After each first cut it also fails the next boot's header and payload reads in turn. A successfully recovered image must be complete. Reopening it or saving identical values must not erase a sector.
- HTTP tests split gzip trailers, drop connections and check exact-capacity uploads. The uploader tests use a loopback HTTP server. They end at the bootloader handoff. [Loss of power during the copy](https://arduino-esp8266.readthedocs.io/en/latest/ota_updates/readme.html#update-process-memory-view) can still require serial recovery.

[MCU coverage and UART replay](../docs/mcu-coverage.md) describes the optional capture test and separates hardware observations from synthetic cases. The recordings stay outside the repository.

## Home Assistant and MQTT

Use a separate environment with Python 3.14, g++ and a local Mosquitto 2 executable on `PATH`. No system broker or running Home Assistant is needed.

```sh
python3.14 -m venv build_output/ha-test
build_output/ha-test/bin/python -m pip install -r requirements-homeassistant-test.txt
build_output/ha-test/bin/python tests/homeassistant_schema.py
build_output/ha-test/bin/python tests/homeassistant_broker.py
```

The schema suite checks 276 non-empty retained configurations against Home Assistant 2026.12.2, including climate, sensor, binary sensor and switch schemas, discovery topics, availability and rendered templates. Unknown fields also fail the test.

The integration suite creates a temporary Home Assistant instance and a private, non-persistent broker on loopback. It covers BHT and BAC, three temperature scales, both floor settings and both initial MCU availability states. Commands issued via Home Assistant pass through the native firmware harness. It also checks opt-in diagnostics, removal, registry identity and state recovery after a broker restart. Cached values can appear before the firmware republishes state. The test waits for distinct fresh values.

## Browser checks

Build `wthermostat` first. The browser test serves the C++ renderer and the unpacked contents of the generated gzip header using local Playwright routes. It blocks remote assets. Use Chrome or Chromium on `PATH`, or install Playwright's browser binaries. Firefox and WebKit may need additional host libraries.

```sh
python -m pip install playwright==1.66.0 greenlet==3.5.6
python -m playwright install chromium firefox webkit
access=$(mktemp -d)
npm install --prefix "$access" --ignore-scripts --no-audit --no-fund axe-core@4.14.1
for browser in chromium firefox webkit
do
  python tests/browser_ui.py --browser "$browser" --axe "$access/node_modules/axe-core/axe.min.js" || exit 1
done
```

Each engine checks layout at 320, 390 and 1280 CSS pixels, with light and dark themes and scripting on and off. The test also exercises touch, keyboard, delayed or lost replies, draft recovery and simultaneous program changes. The optional axe checks cover scripted pages at 390 pixels. Automated checks cannot replace testing assistive technology with users.

The Live WebLog check sends a sample controller report through a local mock WebSocket and waits for it to appear in the log. The native suite also guards against the EasyPrivacy pattern `/weblog.js?`, which matches a versioned script even on the thermostat's own host.

Before changing asset URLs, check the script, stylesheet, image and WebSocket requests against local filter lists. The optional check applies each list separately. It does not change browser settings or send the tested URLs to a service.

```sh
lists=$(mktemp -d)
curl -fsSL https://easylist.to/easylist/easyprivacy.txt -o "$lists/easyprivacy.txt"
curl -fsSL https://easylist.to/easylist/easylist.txt -o "$lists/easylist.txt"
python -m pip install adblock==0.6.0
python tests/browser_ui.py --filters "$lists"/*.txt
```

### Screenshots

Install `cwebp` and ImageMagick 7. Use a standard build matching the configured version, including its staged BIN and gzip. The gallery uses sample settings and a mock WebSocket. The script compares the lossless WebP files with the original screenshots and keeps the seven linked PNG variants.

```sh
python tests/capture_ui.py --output build_output/gallery
```

Inspect the result, then use `--output docs/images/interface` to refresh [the guide](../docs/interface.md). On the two thermostat settings pages a wider mobile viewport shows the full native selector text.

## Target checks

Run `python pio/firmware_budget.py` after a standard build. It checks firmware size, the next upload allowance, static RAM and guarded initializers in flash. The compiler test links two C++ files with identically named local tables and checks the ELF symbol table without executing the resulting image. Keep program-memory tables `constexpr`. The guard check detects a particular failure mode and cannot prove that every flash access is valid.

Run `python pio/check.py` for the CI checks. Run `python pio/analyze.py` separately after building and capturing the gallery. Concurrent PlatformIO commands can clear the generated headers. Inspect the extended per-environment logs under `build_output/validation/static/` even when the analyzers finish successfully.
