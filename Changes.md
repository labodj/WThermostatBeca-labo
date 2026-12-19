# Changelog

Entries run from newest to oldest. The Labo fork starts at 1.24. Downloadable builds and their original release notes are listed on [GitHub Releases](https://github.com/labodj/WThermostatBeca-labo/releases).

## Version 1.28.6

* **Recover when heating stops.** On an affected ESP8266, a timer could jump backwards as the relay opened. The watchdog would then reset a responsive thermostat several seconds later. The standard firmware checks that the timer is moving again and the same watchdog alarm is still far in the future before asking the SDK to reschedule it. The watchdog remains active during normal operation.
* **Keep the clock and controller online.** A separate check against the built-in RTC protects panel timeouts, the clock, network retries and MQTT keepalive from sudden counter jumps. The thermostat requests an early uptime report after a correction so you can identify the event in MQTT.
* **Reconnect after router restarts.** In one failure mode the web page still opened while MQTT and time sync were waiting for Wi-Fi. After three failed retries with an IP address still assigned, the thermostat restarts its Wi-Fi station and reapplies saved settings. The recovery access point stays available if already open. Rejected MQTT logins keep their five-minute pause.
* **Handle older settings safely.** If the stored model is unknown, Home pauses remote controls and links to model selection. The panel keeps working. An invalid day offset defaults to zero without rewriting the saved program.
* **Keep room for updates.** The web server avoids a memory leak when a temporary allocation fails. Smaller network and settings objects and revised compiler options keep the next OTA limit at 524,288 bytes on the 1 MiB layout. The standard image adds 384 bytes of flash and 48 bytes of static RAM compared with 1.28.5.
* **Check the fixes.** Regression tests replay timer jumps recorded on hardware, exercise Wi-Fi recovery and cover legacy settings, partial writes and memory pressure. A separate strict analysis mode checks the firmware without changing the normal build.

**Upgrading from 1.28.5?** Use the standard `wthermostat-1.28.6.bin.gz` for a normal web update. Your settings, schedules, MQTT topics and Home Assistant entity IDs stay in place. No factory reset or serial flash is needed. The timer checks can recover a responsive ESP8266. Repeated resets or power interruptions still warrant investigation.

[Upgrade instructions](README.md#upgrade-an-existing-thermostat) · [Troubleshooting](Configuration.md#troubleshooting) · [Flash layout](Flashing.md#what-an-update-replaces) · [Test guide](tests/README.md)

## Version 1.28.5

**1.28.5 is a quick fix for Live WebLog in 1.28.4.** Thermostat controls, schedules and Home Assistant settings are unchanged from 1.28.4.

* **Open Live WebLog with EasyPrivacy enabled.** A filter matched the old script name and could leave the log empty at every level, including Verbose. The thermostat now serves the local script as `/therm-live.js`. Your browser settings, bookmarks and log levels can stay as they are.
* **See when the log is ready.** A message appears while the script loads. Once connected, the log shows the active level or tells you that web logging is disabled. Choose **Verbose Messages** under **Web Log Mode** to see new controller reports, including repeated readings. MQTT logging can stay off.
* **Check the full path from the controller to the screen.** Browser tests now check that a sample WebSocket message reaches the log. An optional [filter list check](tests/README.md) tests local resource names before release.

### Also included from 1.28.4

* **Home and schedules.** Adjust the dial while viewing room temperature, relay activity and the next period. Preview the week, copy periods between day groups, recover drafts and catch conflicting edits before saving.
* **Heating controls.** Automatic resume preserves OFF and ECO. A manual hold ends at the next period only when resume is enabled and the thermostat is on and outside ECO. Wired relay changes update activity immediately.
* **Home Assistant.** Existing entities keep their IDs. Optional diagnostics show the MCU connection, reset reason and free heap. The thermostat republishes state after discovery.
* **Recovery and storage.** If a panel reply goes missing, the thermostat reads back the state without repeating the command. It keeps the five-minute retry delay after a rejected MQTT login and protects the last valid settings copy during saves.

**Upgrading from 1.28.3 or earlier?** Publish MQTT commands without retention. The firmware ignores replays marked `RETAIN` and rejects ambiguous JSON commands. Review the [1.28.4 compatibility notes](#version-1284) for WebThings responses and unavailable readings.

[Desktop and mobile screenshots](docs/interface.md) · [Live WebLog](docs/interface.md#live-log) · [Logging settings](Configuration.md#logging) · [Upgrade instructions](README.md#upgrade-an-existing-thermostat)

## Version 1.28.4

* **Set the temperature from one screen.** The new Home shows the room temperature, target, relay activity and next period together. Drag the dial and release to send, or use the keyboard and ± buttons. If a reply is lost, Home checks the panel before showing the outcome.
* **Keep unfinished schedules.** Preview the week, copy periods between day groups and recover a draft after reloading the same tab. If someone else changed the program, the editor warns you before saving over it.
* **Keep OFF and ECO as you left them.** With automatic resume enabled, a manual hold ends when the next period starts while the thermostat is on and outside ECO. Editing the schedule or correcting the clock no longer ends a hold. Wired relay changes update activity immediately.
* **Check the controller in Home Assistant.** Existing MQTT entities keep their IDs. Enable the optional MCU connection, reset reason and free heap diagnostics as needed. The thermostat resends state after discovery on reconnect and Home Assistant startup. An unknown ECO target or an invalid reading on the identified BHT panel is reported as `null`.
* **Recover from missed messages.** If the panel misses a command or its reply gets lost, the ESP reads back the state or reconnects to the panel without repeating the command. A rejected MQTT login keeps its five-minute retry delay through Wi-Fi outages.
* **Protect settings and leave room for updates.** The ESP checks the last good settings copy before erasing the other sector. An unchanged save needs no erase. The standard build uses 4,176 fewer firmware bytes and 172 fewer bytes of static RAM than 1.28.3. The next OTA has 524,288 bytes available on the supported 1 MiB layout.
* **Catch regressions before release.** Builds reject guarded initializers in flash. New checks cover serial recordings, interrupted writes, network outages, MQTT discovery with Home Assistant and the interface in three browser engines.

**If you use automations, publish commands without retention.** The firmware ignores command packets replayed with `RETAIN` set. A live retained publish can still arrive with that flag cleared. Duplicate JSON keys, read-only fields and conflicting instructions such as an automatic mode plus a manual target are rejected as a group. A WebThings PUT can return HTTP 202 while panel confirmation is pending. Read the state before retrying. [Command examples](README.md#mqtt-and-webthings-api)

[Desktop and mobile screenshots](docs/interface.md) · [MCU coverage](docs/mcu-coverage.md)

## Version 1.28.3

* **See what a temperature change will do.** Home previews the target and shows whether it will stay on hold, end at the next period or be stored while the thermostat is off. Refreshing the page data preserves the original value of an unfinished edit so changes from another controller remain visible.
* **Compare daily schedules.** Each day uses the same temperature scale. The profile shows the active slot at page load, and the editor can take you straight to a field that needs attention. The network form makes saved passwords read-only while you choose to keep them. The [desktop and mobile guide](docs/interface.md) covers 25 pages and control states.
* **Recover from MQTT interruptions.** A fragmented packet has one deadline. Incomplete or invalid messages cannot deliver partial commands. After reconnecting, discovery starts with a fresh delay. Home Assistant gets time to subscribe after the final configuration message before the thermostat sends its state. Existing topics and entity identifiers are preserved.
* **Recognize a silent controller.** Only a valid heartbeat or an accepted state report refreshes the controller timeout. The receiver can recover the start of the next frame after a dropped byte. The UTC reply uses seven bytes. Fan-coil activity estimates reset when changing between heating and cooling. The [MCU coverage table](docs/mcu-coverage.md) separates recordings from simulated cases.
* **Preserve settings during migration.** Automatic saves wait until the entire settings layout is ready. The firmware retains the existing flash offsets and takes one in-memory snapshot for a configuration change. The standard image is 1,440 bytes smaller and uses 124 fewer bytes of static RAM than 1.28.2.
* **Check updates before installation.** The command-line uploader checks the image layout, length, CRC and gzip stream before connecting. The new receiver waits for a complete request, checks the declared expanded size and verifies the transfer digest when supplied. Older receivers may ignore that digest. Verify the release checksum and keep power connected throughout the update.
* **Test faster.** The 32-bit job installs only the two transport libraries it uses. The 64-bit checks run in parallel. Both retain AddressSanitizer and UndefinedBehaviorSanitizer. CI validates 186 discovery configurations against Home Assistant 2026.12.2.

## Version 1.28.2

* **Recover from an interrupted command.** If the connection drops while Home is sending a change, select **Check state**. The controls unlock when a fresh reading arrives. If the thermostat has kept running, your draft temperature stays available for review. The page never repeats the command automatically.
* **Choose when the weekly program resumes from Home Assistant.** Supported heating and fan-coil profiles now expose the **Resume schedule at next period** configuration switch. It uses the same saved preference as the local Home page. Repeating the current setting avoids a flash write, and a failed save restores the last confirmed value. Existing MQTT topics and entity identifiers are preserved.
* **Report controller availability on reconnect.** When MQTT reconnects, the ESP publishes the controller's current availability before announcing itself online. This prevents a retained message from an earlier boot from making the thermostat appear ready while its controller is still starting.
* **Keep the last valid weekly program.** The firmware checks the order of the controller's reported time slots before replacing the current program. It accepts coincident start times and a final midnight period. Malformed heartbeat and pairing messages are discarded so an invalid pairing request cannot start Wi-Fi recovery.
* **Use less heap.** The buffers for fixed sets of property values now request 148 fewer bytes on the BHT heating profile and 198 fewer bytes on the BAC fan-coil profile.
* **Faster builds and release checks.** CI runs the full regression suite on the 32-bit data model and repeats width-sensitive cases on 64-bit Linux. The build reuses compiled SDK and library objects across version changes and verifies the existing OTA gzip before packaging it. Firmware, symbols and checksums are still generated for each release.

## Version 1.28.1

* **Set a temperature until the next time slot.** On Home, turn on **Resume schedule at next period** to go back to your weekly program automatically. Leave it off to hold your chosen temperature. When the next slot is known, you can open it directly from Home.
* **Keep an unfinished adjustment.** Lock the keypad or visit Settings and come back in the same tab. Your draft temperature is still there. You can also make repeated adjustments with the arrow keys. If the connection drops while sending a command, **Check state** reads the current setting without repeating the command.
* **Edit the weekly program more easily.** Groups show their day names. Copy a day's six slots to one or both other groups, and undo the copy before saving. Changed fields are highlighted. If the program changes elsewhere, you see the differing slots first. You'll also get a reminder before leaving unsaved edits.
* **Check connections and updates.** The Info page puts active Wi-Fi and MQTT problems first. The update page shows whether the selected firmware file fits and checks the running version after restart.

## Version 1.28.0

* Control the thermostat from its local home page while MQTT or Home Assistant is offline. The page shows the current temperature, activity and controls for the active model. It accepts commands once the controller has reported a complete, recent state. A temperature dial with a graduated scale, setpoint stepper and mode buttons adapt to phones and desktops. Room, temperature, confirmed target and activity share one view. Release on the visible dial arc to apply the target. Releasing in the gap or beyond the dial cancels. Keyboard and stepper controls are also available. During adjustment the dial enlarges the proposed target and keeps the measured temperature visible. The interface follows the browser’s light or dark preference. ECO keeps the target read-only. Keypad lock controls the physical panel. Refresh preserves a pending setpoint and shows the age of the snapshot. Settings and maintenance expand on demand.
* Edit one group of six periods at a time and save all groups together. Preview all 24 hours of a schedule day and the next period using the thermostat's clock and configured day offset. The preview handles transitions between day groups, equal start times and a final midnight period. Copy a group's six periods to both other groups, review the edits and save once. Stale forms open a draft comparison and leave newer changes intact. Field errors identify the group and period. The existing editor also works with JavaScript disabled.
* Share common Home Assistant discovery fields across profiles to reduce flash usage. Serve compressed browser assets directly from flash. The schedule editor and Live WebLog each load their own script on demand. The minimal OTA image omits both scripts.
* Use the local `.bin.gz` file for a smaller OTA upload. Both normal and minimal builds use Xtensa linker relaxation, Terser and compact shared HTML templates. The updater uses the full sector-aligned space between the running firmware and the first reserved settings sector.
* Keep the registered default when a legacy text field is fully erased. Preserve intentionally empty strings and populated fields that start with an erased byte. Bound network-string migration reads and copies, and reject an unterminated source field before writing to flash. Existing EEPROM layouts and Home Assistant device identities are preserved.

## Version 1.27.12

* Read multi-data-point MCU reports in full. Validate every field boundary before applying a report and keep recognized readings when a controller adds an unknown data point. BAC fan-coil units now wait for confirmed system mode and fan speed before announcing MCU availability.
* Accept the wider setpoints and weekly programs that supported panels can report. Remote controls keep their profile limits. Changing the configured BHT/BAC model takes effect on reboot, so the running controls continue to match the active hardware profile.
* Preserve full device identity and Wi-Fi/MQTT credentials when memory is tight. A rejected configuration save rolls back, returns the original error and leaves the thermostat running. Improve EEPROM transaction cleanup and recovery of unset properties.
* Protect outgoing MQTT packets during slow TCP writes and give each HTTP schedule request its own response buffer. Bound WebLog heartbeat traffic, keep Digest challenges expired across timer rollover and check the OTA image size before loading it into memory on the host.
* Add an opt-in UART capture build and host tools for recording and decoding both directions. The collector supports administrator login, and both capture and OTA upload support UTF-8 passwords. Document the sensor-selection reports observed on the tested BHT-6000 Round, including the limits of inferring probe presence or the ECO setpoint. The regular release image omits the capture buffers.
* For C++ users of the bundled WAdapter library, the property type is now fixed at construction. Replace calls to `WProperty::setType` with construction of a property of the required type.

## Version 1.27.11

* Keep the last valid controller state when a serial read is interrupted or a report contains an invalid flag or manual setpoint. Accept the full 35 °C manual range on controllers configured for 0.1 °C steps. The schedule editor uses the limits of the selected controller profile.
* Reject an incoming MQTT packet that exceeds the receive buffer before delivering any payload. Account for the complete header, acknowledge QoS 1 deliveries even without a callback and check the broker's response to a QoS 0 subscription. A keepalive of zero disables pings.
* Preserve the active settings layout if a flash write fails. After migration, append new settings at the correct offset. Save each numeric property from one reading and reject values that exceed its stored width. Existing settings keep their on-flash format.
* Reject incomplete IPv4 addresses in network settings and fall back to DHCP when the stored static configuration cannot be parsed. Reject invalid UTF-8 in JSON commands and preserve valid JSON output for malformed text and exceptional numeric values.

## Version 1.27.10

* Open Network Configuration with Live WebLog running on a tighter heap. The page checks space as it grows and gives a readable retry message when the transport needs the remaining memory.
* Keep network settings intact if a form copy fails. Recheck device programs when the first controller report is lost. Handle WebLog client teardown and web server restarts safely.
* Add Home Assistant keypad lock discovery, stagger discovery on reconnect and retry failed publications with backoff. Keep the login retry delay when Wi-Fi reconnects after rejected broker credentials.
* Check release images, their variants and their checksums before publishing the firmware package.

## Version 1.27.9

* Read a single MQTT property with an empty command payload. Direct requests for available values receive both the documented reply and the historical short reply. A sensor that has not supplied a reading no longer publishes a placeholder as its value.
* Republish controller availability and programs after a broker reconnect, including a reconnect between two device loop iterations. Skip MQTT reconnection while an OTA restart is pending.
* Allocate the MQTT packet buffer on demand and retry if memory is unavailable. Store the active network options in one byte and reuse existing text values for MQTT replies. Existing settings and schedules remain compatible.
* Show MQTT connection and login status on the Info page. Accept trailing slashes on WebThings URLs, bound the serial monitor’s pending input and fix a duplicate declaration in the optional heating/cooling header.

## Version 1.27.8

* Send a consistent date and weekday to the thermostat MCU when UTC and local time fall on different days. Each time update uses a single calendar conversion.
* Limit automatic retries for an undelivered MQTT state or schedule to once per second. A device waiting to retry does not delay updates from other devices.
* Skip temperature formatting when its log level is disabled. The minimal OTA firmware also releases 1 KiB of heap by omitting the unused serial receive buffer.
* Check the complete embedded version and firmware variant when packaging release images.

## Version 1.27.8-rc.1 (local candidate)

* Introduced the UTC weekday fix, bounded MQTT retries and smaller minimal firmware included in 1.27.8. The final release also avoids formatting disabled setpoint logs and checks the identity of each packaged binary.

## Version 1.27.7 (local build, included in 1.27.8)

* Keep the previous settings snapshot during flash writes. The first changed save migrates existing settings automatically.
* Recover from wireless outages, rejected MQTT credentials, short network writes and an unresponsive thermostat MCU. Serve schedules after the MCU has supplied them.
* Synchronize time in the background and retain the last valid time for up to 48 hours offline.
* Build Home Assistant discovery directly in the MQTT buffer. Retry incomplete payloads and return HTTP 503 when a complete schedule response is unavailable.

## Version 1.27.6

* Wait for the broker to acknowledge subscriptions before announcing availability. Preserve pending state updates after a send failure and protect incoming MQTT packets while logging.
* Reject malformed MCU schedules and HTTP single-property writes that name another property or add unexpected fields. Skip MCU message formatting when logging is disabled.
* Update the ESP8266 Arduino core and toolchain. The normal build used 356 fewer bytes of static RAM than 1.27.5.

## Version 1.27.5

* Restore the schedule read endpoint and wait for programs from the MCU before reading or changing them. Initialize optional controller data at startup.
* Retry failed MQTT subscriptions and state publications. Keep expired NTP time invalid through timer rollover and reject negative values for unsigned properties.
* Fix relay pin reads, nested JSON separators, property bounds and recursive callbacks. Update Home Assistant discovery only after a successful configuration save.

## Version 1.27.4 (development build)

* The schedule page gained explicit waiting and save-unavailable messages while the controller was still supplying its programs. These messages are present in the archived 1.27.4 firmware and shipped publicly in 1.27.5.

## Version 1.27.3

* Update the official ESPAsyncWebServer dependency with fixes for partial TCP writes and the lifetime of queued HTTP response and handshake buffers.

## Version 1.27.2

* Use the official ESPAsyncWebServer package and update the ESP8266 TCP dependency to fix client lifetime during a connection abort.
* Keep network defaults on blank or unrecognized EEPROM. Recognized older settings still migrate.

## Version 1.27.1

* Give Home and Live WebLog a confirmation screen for MCU resynchronization. A user can now cancel before restarting the handshake.
* Add WThermostat-Labo branding and direct links to downloads and support. Clarify the active WebLog level and organize the Info page.

## Version 1.27.0

* Report failed configuration saves, roll back in-memory changes and preserve saved passwords when a form leaves them untouched. Improve Digest login and allow protected configuration forms to work without JavaScript.
* Keep the web interface usable with fragmented memory or a slow log viewer. Stream bounded WebThings responses and report incomplete output.
* Validate MQTT command batches, preserve incoming commands during logging, and correct BAC state metadata, missed daylight-saving transitions and periodic publication across timer rollover.
* Pin the maintained async networking dependencies and publish firmware checksums, build manifests and matching symbols.

## Version 1.26.0-labo

* Switching from a program to a manual temperature now sends both commands to the controller. Refreshing a reported target preserves the current mode.
* Fix the last schedule period at midnight, power-off reporting, ECO setpoints and BAC cooling and fan state. Preserve the manual target while ECO is active.
* Extend storage for hostnames, broker settings, topics and credentials while preserving older configuration layouts and device identity. Update the Home Assistant and configuration guides.

## Version 1.25.0-labo.5

* Open a temporary recovery AP after a sustained Wi-Fi or static-gateway failure and keep trying the configured station connection. Retain the BSSID lock on reconnect and choose an alternate AP subnet when necessary.
* Add temporary local administrator recovery through the thermostat's physical Wi-Fi setup gesture. Support full-length Wi-Fi passphrases and 64-digit hexadecimal PSKs.

## Version 1.25.0-labo.4

* Update Home Assistant discovery for supported profiles and preserve discovery identifiers. Add optional administrator login for configuration, firmware uploads, WebThings writes and live logs.
* Add optional access-point locking by BSSID and Wi-Fi recovery. Bundle WAdapter, pin the ESP8266 build tools and add host, Home Assistant and static-analysis checks.
* Fix incomplete schedule pages on low memory so the Save and Back buttons remain accessible at all supported temperature precisions.

### Earlier 1.25.0-labo builds

| Version | Changes |
|---|---|
| `1.25.0-labo.3` | Make administrator login optional. Preserve the existing choice when saving older forms and keep login enabled when migrating existing configurations. |
| `1.25.0-labo.2` | Fix the native test build on systems with fortified glibc, and document Arduino firmware image CRC validation. |
| `1.25.0-labo.1` | Update Home Assistant discovery, add authenticated administration and OTA, and introduce BSSID locking with timed recovery. Bundle WAdapter, pin the toolchain and add native and integration test gates. |

## Version 1.24

* Start the Labo fork with an updated ESP8266 Arduino core, Espressif SDK 3.0.5 and ESP32Async networking libraries. Tune flash and memory placement to keep the normal firmware within the 1 MiB OTA budget.

## Version 1.23-fas (upstream tag v1.23.beta1-fas)

* Support for static IP-Addresses - thanks to @N-b-dy
* Support for current IP-Address sensor for Home Assistant - thanks to @Henry-Sir
* Fix for new Home Assistant Autodiscovery format  (fixes [#205](https://github.com/fashberg/WThermostatBeca/issues/205))

## Version 1.22-fas

* Fixes invalid JSON responses/escaping (fixes #153)
* Fixes MQTT-Reconnect
* Doc updates

## Version 1.21-fas

* reimplemented Away-Mode with Preset (Heating and A/C)
* fixed scheduler-Mode with Preset 'Scheduler' (A/C)
* updated docs and samples

## Version 1.20-fas

### Changes in this Release

* HA 2022.9 compatibility #153, #146. Thanks to @labodj
* Update to latest dependencies and compatibility @labodj/@fashberg
* decreased minimum temp by @zawasp  / #98
* removed away-mode @jressel01 #148

### And Build CI updates

* moved from travis-ci to github-actions @fashberg

## Version 1.19-fas (upstream tag v1.19.beta1-fas)

* Fix/Enhancement #54: If enabled, all single Properties are sent out every notification interval, not only if changed
* Fix #52: Documentation on SSID and renamed Wifi to WiFi
* Fix #53 and #64: Boolean Values wrong

## Version 1.18-fas

* Fixed Relay State Calculation #26 again
* Daylight Saving Bug #62 fixed

## Version 1.18.beta1-fas

* Revisit the thermostat deadzone calculation for upstream issue 20. The 1.18 release records the heating and daylight-saving fixes above.

## Version 1.17-fas

* Fix Relay State Calculation #26 - thanks IATkachenko
* Fix reported targetTemperature for Schdule Mode #50

## Version 1.16-fas

* NewFeature: RelayStateCalculation - shows current state of heating/cooling
* NewFeature: WLAN Signal Level (RSSI) visible (MQTT, Info-Page, HASS)
* NewFeature: Full Support for BAC-002 with Home-Assistant autodiscovery
* HASS Climate Autodiscovery BAC-002
  * removed 'auto' from Read/Write-Property ``mode`` (not supported by device). Valid Modes: ``["heat","cool","fan_only","off"]``
  * Read/Write-Property ``holdState`` with possible values ``["scheduler", "manual", "away"]`` - switches between Scheduler, Manual and Eco-Mode
  * Fixed fanMode behaviour (auto-mode now working, setting fan does not switches to fan_only)
  * Fixed manual configuration snippet in README.md
* NewFeature: Live WebLog in Browser (WebSockets)
* NewFeature: Workaround for imprecise clock on LCD
* NewFeature: All Information on Info-Page
* Develpment: Gitpd support (<https://github.com/fashberg/WThermostatBeca#cloud-development-using-gitpod>)
* Develpment: Travis CI support (<https://travis-ci.org/github/fashberg/WThermostatBeca>)
* Develpment: platformio_override.ini documentation and sample
* Small Fixes/Enhancements
  * ecoMode temperature Fixed to 20 degrees (not changeable in MCU) #32
  * WebThings autodiscovery fix
  * IceBucketChallenge: Support for negative temperatures
  * Apple Captive Portal support
  * Case Insensitive true/false (HomeAssistant Uses "True" if boolean values are enabled) #32
  * Typos

### 1.16 upstream previews

| Tag | Changes introduced in the preview |
|---|---|
| `v1.16.beta6-fas` | Fix the Info page, improve the precision of the time sent to the MCU, and remove old Home Assistant discovery entries when settings change. |
| `v1.16.beta5-fas` | Fix BAC-002 hold-state handling and the Info page. |
| `v1.16.beta4-fas` | Expose thermostat and clock diagnostics, correct BAC HVAC, fan and hold modes, and add Gitpod and Travis build support. |
| `v1.16.beta3-fas` | Add BAC-002 climate discovery and update the documentation. |
| `v1.16.beta2-fas` | Accept Home Assistant boolean values regardless of case. |
| `v1.16.beta-fas` | Correct the ECO temperature, fix WebThings discovery, support negative temperatures, add Apple captive-portal handling and expose Wi-Fi signal strength. |

## Version 1.15-fas

* Bugfix issue #20: Hardware Hacks not saved (thanks ilkkaolavas)
* Bugfix: no instant mqtt reconnect after network-reset mode
* New: floorSensor configurable (default off). If Off: not shown in MQTT/WebThings
  * If enabled und HASS-Autodiscovery also enabled: show additional Sensor in HASS
* New: Support changing switchBackToAuto via MQTT
  * saved in EEPROM permanently on Change
  * mosquitto_pub -h mqtt -t TOPIC/cmnd/things/thermostat/properties/switchBackToAuto  -m "true"
* Bugfix: Crash on setting non-existant property using MQTT
* Bugfix: No default clock settings after fresh install
* Improvement: Show empty Passwordfield if password is empty instead of \_\_NOCHANGE__
* by Folke Ashberg <folke@ashberg.de>

## Version 1.14-fas

* MQTT Last Will & Testament (topic/tele/LWT)
* MQTT Hass Availibility Topic Support (also with autodiscover)
* Support for switching back automatically from manual temperature to scheduled temperature
* Reading NetworkSettings support for 1.00-1.11 and 1.xx-fas Versions
* Writing NetworkSettings same way Version >=1.09 does
* Changed '_' in default hostname to '-' to be RFC952 compliant
* Changed default Hostname to "Thermostat" (to fit hostname in 16 chars)
* Show passwords fields in ClearText on Request
* by Folke Ashberg <folke@ashberg.de>

## Version 1.13-fas

* Never use thirteen (tm)

## Version 1.12-fas

* HASS Autodiscovery interval fix #10 (thanks again austwhite)
* installation documentation
* by Folke Ashberg <folke@ashberg.de>

## Version 1.11-fas

* HASS Autodiscovery Fix and Improvements
* by <https://github.com/austwhite>
* platform.io automatic firmware naming
* documentation updates
* fixed targetTemp wrong on change from scheduleMode to Manual #9 (thanks austwhite)
* by Folke Ashberg <folke@ashberg.de>

## Version 1.10-fas

* introduced -minimal version for interim-upgrade on small sketch size
* new "action" property for hass - thanks austwhite
* keep only WLAN settings from compatibility Firmware
* Fix too less page-buffor for startpage (reboot button missing)
* Uptime seconds fix
* by Folke Ashberg <folke@ashberg.de>

## Version 1.09-fas

* WebThings back working (/things) - thanks erelor
* Optional sending of changed values to its own MQTT topic with no JSON - thanks Bettman66
* by Folke Ashberg <folke@ashberg.de>

## Version 1.08-fas

* New Feature: Supports now Climate Autoconfiguration for Home Assistant (optional)
* New Feature: Switch Off (middle-button), then Longpress Down-Button, Beca switches to AP-Mode with default Password
* Automatic Wifi Fallback now optional
* Bugfix state cooling (wrong setting in EPROM, was not configurable)
* Temperature Precision 0.5/1.0
* some upstream fixes from klausahrenberg 1.03
* by Folke Ashberg <folke@ashberg.de>

## Version 1.07-fas

* Device goes to AP-Mode if Wifi is not available/fails and switches back after 5 Minutes
* enabled WLAN auto-reconnect
* current Passwords not outputted to websites
* config page opens automatically as captive Portal on android devices if in AP mode
* Clock NTP Resync fix
* uptime in clock status
* fixed several memleaks
* by Folke Ashberg <folke@ashberg.de>

## Version 1.06b

* fixed json buffer size (WebThings)
* by Folke Ashberg <folke@ashberg.de>

## Version 1.05b

* Fix for heating/cooling devices (systemMode/fanMode)
* by Folke Ashberg <folke@ashberg.de>

## Version 1.04b

* moved webthings-page to /webthings (DNS-Discovery adopted)
* root-page is now config-page
* new Logging to MQTT
  * old logMcu removed
* removed worldtimeapi and implemented own offline hanling of timezone and daylightsaving
* schedules editable on web GUI
* send changed schedules via MQTT if changed manually on device
* PLEASE CHECK all Settings after Upgrade!
* by Folke Ashberg <folke@ashberg.de>

## Version 1.03b

* fix: Scheduler: wrong MQTT returned on empty payload.
  requesting mqtt <your_topic>/cmnd/things/thermostat/schedules with empty payload suppose to return json to the <your_topic>/stat/things/thermostat/schedules
  but returned to <your_topic>/stat/things/thermostat/properties
  Thanks to nimda5 <https://github.com/klausahrenberg/WThermostatBeca/pull/81#issuecomment-598461168>
* fix: scheduler gave no MQTT response every 2nd command
* fix: responded twice on empty payload
* by Folke Ashberg <folke@ashberg.de>

## Version 1.02b

* Fix: logMcu command is now working again (&lt;TOPIC&gt;/cmnd/things/thermostat/properties/logMcu)
* Fix: manual temperature change on device now updated in realtime
* stats/things/thermostat now with MQTT-Retain-Flag
* stats/things/thermostat now every 60 seconds
* more debug and log messages with logMcu
* by Folke Ashberg <folke@ashberg.de>

## Version 1.01b

* MQTT Topics devided into 'cmnd' for receiving and 'stat' for sending
* Added new paramter 'Mode' controlling and monitoring both parameters deviceOn and schedulesMode
* Better Home Assitant Support
* by Folke Ashberg <folke@ashberg.de>

## Version 1.00

* Fix: ESP disconnected and was not reconnecting automaticly

## Version 0.99

* Serveral fixes for webinterface (e.g. Upload in Chrome was not working)
* Fix schedules. ESP was hanging in endless loop in last 2 schedules of day

## Version 0.98

* Webserver can't be disabled anymore to ensure that thermostat can configered all the time
* MQTT port can be configured now
* Serveral fixes for webinterface (Saved message, no timeout, clock settings)

## Version 0.97

* Improved behavior for targetTemperature. If target is changed via MQTT/Webthing and thermostat is in 'auto mode', the thermotat switches in 'manual mode' now. Before only the target for 'manual mode' was changed, but had no effect when thermostat was in 'auto mode'
* Fix: targetTemperature gives correct actual value now, when in 'auto mode'

## Version 0.96

* Supports Mozilla Webthings, properties like temperature, desiredTemperature, On/Off, manualMode are available in a fancy web interface which can control the device outside your home network also. MQTT still supports more properties.
* Device configuration via Web-Interface added for things like: Model, NTP-Server, Timezone API, Weekday offset
* Heating relay status supported. To make this work, a hardware modification is needed: 2x10kOhm resistors have to be soldered to IO 5 of the ESP. For detailed description with pictures, see here: <https://github.com/klausahrenberg/ThermostatBecaWifi/issues/17#issuecomment-552078026>
* ArduinoJson library removed, own json creation and parsing implemented
* ESPAsyncWebServer library removed because of memory issues
* Fix: Automatic reconnection after loss of network should work now

## Version 0.95

* Fix: Buffer for time zone sync increased again to 1024. Length of "http://worldtimeapi.org/api/ip" response had increased because of new parameters

## Version 0.94

* Fix: Schedule temperature can now set in 0.5 steps

## Version 0.93

* Fix: Property "systemMode": Changing of cooling mode at the device should trigger an mqtt message now.
* Fix: Property "schedules": Changing of schedules at device should trigger mqtt messages now.

## Version 0.92

* Fix: Property "systemMode" corrected

## Version 0.91

* Property "systemMode" for model BAC-002-ALW added; possible values: "cooling"|"heating"|"ventilation"
* Property "schedulesDayOffset" added (default: 0); details see description
* Property "thermostatModel" added; values "BHT-002-GBLW"|"BAC-002-ALW"; only readable. Model will be configered by the firmware based on the results of the MCU at device initialization
* Property "actualFloorTemperature" only in device state message included at model BHT-002-GBLW
* Property "fanSpeed" and "systemMode" only in device state message included at model BAC-002-ALW
* Removed some detail informations about the time sync from standard device state message. Details must be requered with a separate clock command
* Fix: schedules for model BAC-002-ALW should now read correctly out of the device
* Fix: wrong clock time zone calculation corrected, if DST was active

## Version 0.9

* Fix: logMcu command is now working
* Fix: webService command is now working: README.md corrected to command 'webServer'. However, now are both words working.
* Fix: locked command is now working with payload false
* Fix: changing the webServer command does invoke a state update over mtqq now

## Version 0.8

* Support for fan at some models with property "fanSpeed" wit states "auto"|"low"|"medium"|"high". If no fan is available at thermostat, "fanSpeed" will always stay at "none"
* With MQTT parameter "logMcu" true|false raw commands from MCU will forwarded to MQTT. By default disabled/false
* IP address added in json state message
* Fix: Devices with cooling/heating function do not sent actualTemperature, actualFloorTemperature and schedules at initialization - the result was, that never a device state was reported to MQTT because the information was incomplete. The state will be send now, even not all information are available yet

## Version 0.7

* increased JSON buffer in KaClock.cpp to prevent parsing failure
* definition of NTP_SERVER in ThermostatBecaWifi.ino to set a NTP server near by
* state request via mqtt
* state record includes now IP address of thermostat and if webServer is Running or not

## Version 0.6

* initial version
