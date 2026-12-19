# WAdapter vendored

Source: https://github.com/fashberg/WAdapter

Base revision: 6af11014c2e9763946a5ca35567641c440879d2d (2023-08-26).

Kept in this repository so firmware fixes and dependency changes can be reviewed and built together. Preserve upstream notices.

## Local contracts

Reconcile upstream changes with this fork before replacing files. In particular, keep the following behavior covered by [host tests](../../tests/README.md).

- `WAdapterMqtt` forwards the received RETAIN bit to its message handler. `WNetwork` handles Home Assistant birth separately and suppresses retained commands. Its wait callback lets the serial receiver drain between network operations.
- `WDevice` and `WProperty` distinguish startup readiness, requested writes and confirmed state. `WJsonParser` validates the complete flat property object before applying it. The thermostat’s write policy owns combinations specific to the panel.
- `WSettingsFlash` verifies the source generation before erasing the other sector. Keep offsets, generation ordering, CRC coverage and legacy migration compatible. `WSettings` handles registration, rollback and no-op saves.
- `WPageResponse` reserves heap for the transport. `WCheckedPrint` propagates short writes so incomplete output cannot be treated as a successful response. Browser assets are maintained under [ui](../../ui/) and generated at build time.
- `WNetworkDevice` reuses existing MQTT network telemetry for restart and heap diagnostics. Integration tests exercise reconnect, discovery and state recovery against a temporary broker.
- `WCounterGuard` checks the SDK timebase against the independently sampled RTC. Use the same elapsed-time source for a timer's start and expiry. Keep raw SDK timestamps separate. The application owns the watchdog alarm check.

The pinned ESPAsyncWebServer build has a [temporary buffer workaround](../../tests/README.md#web-library-updates). Review it when changing the dependency.

The application owns the panel protocol, UI controls and discovery entities under [WThermostat](../../WThermostat/). Check both profiles and the minimal build after changing the library.
