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

- Counter tests inject and reverse steps across relay transitions, including a UART response during a network wait and an SNTP sample between two steps. They cover both 32-bit counter rollovers, a one-millisecond reversal just after a write, a jump and return within one RTC tick, invalid RTC calibration and genuine delays. The panel test drops a heartbeat after 59 seconds of silence. The MQTT tests distinguish a queued PINGRESP from a missing response at the real keepalive deadline and check the login retry interval. These host simulations cannot reproduce a physical ESP8266 watchdog reset.
- The MAC alarm tests replay two ESP8266 captures at relay release. In one, an unchanged alarm moved 706 seconds ahead and the device reset. In the other, the alarm moved 212 seconds ahead and the device recovered. The decision requires a previously normal alarm, a lead of at least five seconds and an advancing counter on a second pass. The tests also simulate loss of bit 31 or a high word. A normal low-word rollover, an expired or replaced deadline, a frozen timer and a single bad reading must leave the watchdog alone. Native tests exercise the decision and the application clock. Recheck both words of each register, the alarm interval and the restart sequence in the linked SDK before changing the pinned core.
- `test_clock.py` checks both ends of each representable UTC day through February 2106. A second test compares every minute from 15 December 2026 up to 15 December 2038 with `Europe/Rome`. That covers 24 seasonal changes and 88 wraps of the 32-bit millisecond counter. UART tests check UTC and local time frames across a Sunday/Monday year boundary.
- `test_resilience.py` exercises rejected logins, retry intervals and Wi-Fi interruptions over 3,653 simulated days. A separate combined run uses `native/endurance.cpp` to interleave DHCP, BSSID recovery, DNS/TCP failures, login rejection, broker recovery, missing ping responses and UART traffic. Each day also includes a stalled station with a local IP during the five-minute broker cooldown. These simulations advance a virtual clock and skip idle time. They do not measure physical endurance or real-time scheduling.
- `test_wifi_bssid.py` replays SDK states 7 and 6 with an IP still assigned. It checks station restart across a timer wrap, the selected BSSID and recovery AP, and deferral during OTA. The simulated radio models association after a station restart. A physical radio test is needed to verify that the SDK recovers on a particular access point.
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

### Static analysis

Run `python pio/check.py` for the CI checks. Finish building and capturing the gallery before starting the extended checks. Concurrent PlatformIO commands can clear generated headers.

```sh
python pio/analyze.py
python pio/analyze.py --strict
python pio/analyze.py --strict -e wthermostat --tool cppcheck
```

By default both modes inspect the application and its included headers in all three profiles. Use `-e` and `--tool` to repeat one check. The target compiler always supplies the built-in macros and verifies the ABI. The Clang model checks pointer, integer and floating-point sizes, alignment and unsigned `char`. The virtual header overlay handles a GCC extension without changing the installed SDK.

The optional strict mode was tested with Xtensa GCC 10.3, Clang and clang-tidy 23, and Cppcheck 2.23. It adds GCC stack reports, Clang `-Weverything`, a broader clang-tidy rule set, deep path analysis with textual traces and Cppcheck safe checks. Allow extra time and memory. Each profile has its own `strict/` directory under `build_output/validation/static/`. The ordinary reports stay in the parent directory.

Review the command lines, versions, exit codes and diagnostics together. Success means the tools finished. They may stop exploring some paths or assume inputs that callers exclude. Confirm a warning against the target, callers and a regression test before changing the firmware. These checks do not analyze every separately compiled library source or the prebuilt SDK archives.

### Web library updates

The [build middleware](../pio/web_buffer.py) generates a copy of the pinned [web library source](https://github.com/ESP32Async/ESPAsyncWebServer/blob/136daa499d2cf1962909304b83b9666740a070b6/src/WebAuthentication.cpp#L82-L135) under each profile's build directory. It uses a 16-byte local array aligned for `uint32_t` so a failed second allocation cannot strand a caller's output buffer. The original dependency stays intact.

When updating ESPAsyncWebServer, check whether upstream has fixed the allocation paths. Remove the workaround and its test once the issue is resolved. If the source hash changes, review the new implementation before updating the build script. Recheck the target stack and run `tests/test_build_tools.py` and `tests/test_digest_auth.py` with the new dependency.
