# WAdapter (vendored)

ESP8266 network and device support used by [WThermostatBeca-labo](../../README.md). This copy is maintained with the thermostat firmware and is not a separately released library.

It provides:

- Device properties, local web configuration, MQTT and WebThings access.
- Wi-Fi reconnection with optional BSSID locking and a recovery AP after persistent network faults.
- Static IPv4 validation and local gateway checks without depending on Internet access or MQTT availability.
- Optional administrator login, UTF-8 HTTP Digest, configuration form protection and firmware uploads.
- Wi-Fi passwords up to 63 bytes or a 64-digit hexadecimal PSK, preserving legacy configuration field offsets.
- A five-minute local login recovery window when the thermostat MCU requests Wi-Fi setup from its panel. Automatic fallback does not bypass login.

Static web assets borrow their PROGMEM data instead of copying whole bodies into RAM. HTML responses use bounded 256-byte blocks, released as the transport consumes them. Admission checks total free memory separately from the smaller contiguous-block requirement; callers handle rejected or failed allocations. Asset requests use a smaller reserve than full pages, so a cold browser cache can load CSS and JavaScript alongside the page.

HTML rendering releases request headers after authentication and origin checks. Admission includes an 8 KiB margin beyond the estimated page size for transport and other requests. Concurrent large pages can therefore receive HTTP 503; retry after the other transfer finishes. TCP abort detaches the client before invoking callbacks that may destroy it.

Flash asset admission reserves 1 KiB for response objects and headers, not a full transport window. The library uses its standard two-MSS send buffer. Its allocation is checked, and transport retries later when memory is unavailable. Core POST forms carry a server-generated CSRF token, including Home buttons and Live WebLog actions; GET forms carry none. Form protection does not depend on JavaScript.

ESPAsyncWebServer is pinned to official commit `136daa499d2cf1962909304b83b9666740a070b6`. Transport integration tests extract the installed library's send routine and verify exact bytes and completion under bounded TCP space and empty-source retries. Register the global WebLog handler by reference: its lifetime belongs to the application, not to a server instance.

HTTP authentication checks boot-local Digest challenges, request targets and nonce counters, including parallel requests. JSON and HTML responses use `WCheckedPrint` with an 8 KiB limit. HTML page callbacks receive this checked writer instead of the underlying response stream. Formatting failures, short writes and oversized responses invalidate the response; a failed page is discarded before sending HTTP 503. `WPageResponse` avoids a contiguous 6 KiB network-form allocation and copy-before-free growth; the complete page is validated before any successful response is sent. Live WebLog skips messages below an 8 KiB largest-free-block reserve or when a client queue is full; the build caps queues at four messages. MQTT logging is independent of WebLog backpressure.

## Saving settings

Register all fields before opening a configuration transaction. During a transaction, setters return `nullptr` for unknown keys. `WSettings::beginUpdate()` snapshots cached values in one allocation. `endUpdate()` commits the registered fields and extension records together or restores the previous values in RAM. Check its return value before reporting success or rebooting. Automatic saves wait until any pending network or application migration finishes. A failed write blocks automatic saves until a complete recovery save succeeds.

The 1,024-byte image retains the original byte offsets. The full firmware uses bytes 0–1 for version flags, 2–274 for network settings, 275–340 for the clock, 341–353 for the thermostat and 354–359 for logging. The thermostat and logging sections preserve their eight and four reserved bytes in three little-endian 32-bit fields. Keep these positions when adding settings. Registered fields must end before byte 504, where the BSSID record starts. The extended Wi-Fi password starts at 512 and the extended MQTT and identity strings at 640.

All three firmware builds reserve sectors `0xFA000` and `0xFB000`. The first changed save goes to the spare sector, preserving the legacy image. Subsequent saves alternate sectors. The writer erases the inactive sector, writes and verifies the payload, then writes the generation and CRC header. Unchanged bytes require no erase. At boot the loader tries the newest valid record first. A failed final verification can leave the new record on flash. Reboot and check the loaded values before retrying.

[Native flash tests](../../tests/native/settings_flash.cpp) simulate interrupted writes, read failures and individual bit flips. Both valid records can still be lost to physical damage. A legacy image has no CRC. The settings journal does not protect the separate firmware installation step against power loss.

The network form returns HTTP 503 if it cannot read the full saved credentials or device identity. Retry when memory is available. A flash read fault requires a reboot to reload the journal. Existing settings stay in flash throughout recovery.

## Properties

Choose the property type in its constructor. The type determines the active value, ownership of the string buffer and the EEPROM field width. Use a new property when a different type is required.

Property subclasses with additional constraints override `isValidValue()` without checking writability or changing state. `canParse()` additionally enforces read-only status. This lets JSON batches validate all known values before callbacks can change which properties are writable.

The thermostat application connects its MCU setup callback to local recovery; WAdapter does not require buttons wired to the ESP8266. Minimal bridge builds omit the thermostat MCU integration.

See the main [setup and recovery instructions](../../README.md#administration-and-security), [build instructions](../../README.md#build-and-test) and [GitHub Releases](https://github.com/labodj/WThermostatBeca-labo/releases) for supported firmware versions and downloads. Tests and build dependencies are managed at the repository root.

ESPAsyncWebServer is pinned to the official repository and ESPAsyncTCP to the labodj maintenance fork, both at full commit SHAs. Firmware builds do not patch dependency sources. When updating either SHA, rerun the transport tests and firmware builds.

The labodj/ESPAsyncTCP fork is based on official 2.0.0. Its issue 511 fix preserves the abort result when lwIP invokes a callback that destroys the client. The pinned TCP fork also leaves empty outputs pollable, so allocation failures can recover. Tests defer reading queued bytes until after callbacks return and exercise bounded TCP space, empty-source retries and allocation failures.

Partial writes are counted before deferring the remainder. Integration tests cover exact delivery across partial writes, temporary allocation failures and pending TCP output.

Queued TCP data is retried from polling after temporary output failures, even with a full send queue. Accepted byte counts reflect queued bytes, preventing duplicate resubmission. Persistent output failures retain the timeout. Experimental per-connection TCP snapshots and global counters are not included in normal firmware.

The TCP lifetime, byte-count and output-retry fixes live in the versioned TCP dependency. The pinned official server also includes the ESP8266 header-allocation guard.
