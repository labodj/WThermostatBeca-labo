# Configuration of Thermostat

This document describes the first configuration steps after flashing of firmware. The firmware supports MQTT messaging and
Mozilla Webthings. Both can be running parallel.

The [desktop and mobile screenshot guide](docs/interface.md) shows the controls, settings and recovery screens with example data. Select an image in the guide to inspect it at full size.

Steps are in general:

1. Connect to the WiFi Access Point of the Thermostat
2. Connect to Thermostat GUI and Configure Network access
3. Configure MQTT (optional)
4. Connect to Thermostat GUI again in your network
5. Configure thermostat device (model selection)
6. Configure clock settings

## Login, Wi-Fi passwords and recovery

With v1.25.0-labo.5 and later, administrative access normally uses **admin** and the saved Wi-Fi password. Initial setup is available before Wi-Fi credentials exist. You can disable **Require administrator login** in Network Configuration; MQTT credentials are separate.

Wi-Fi passwords may contain 8–63 bytes, including spaces and punctuation, or exactly 64 hexadecimal digits. HTTP Digest declares UTF-8 for non-ASCII passwords. Your access point must accept the same bytes. Leave **Keep saved Wi-Fi password** checked when changing other settings. To replace the password, uncheck it and enter the new value. With JavaScript enabled, checking it again clears your draft and makes the field read-only. The same applies to MQTT. An open Wi-Fi network requires administrator login to be disabled. Stored passwords are never included in the page source.

AP fallback is enabled once when upgrading from older settings and subsequently follows your saved choice. It opens an AP after a persistent Wi-Fi failure, or a persistent gateway failure with static IP, while keeping station reconnection enabled. It does not open on every healthy boot. An automatic recovery AP keeps administrator authentication enabled.

If you forget the administrator password, use the **Wi-Fi setup function on the thermostat panel**. The thermostat MCU sends this request to the ESP8266 over UART; no extra ESP buttons are required. On supported controllers, this opens an AP-only recovery window for five minutes at `http://192.168.4.1`, with AP key `12345678`. Access through that AP can change network/login settings without the forgotten login. Disable the login requirement while retaining the saved Wi-Fi password, or enter replacement credentials, then save. Configuration is not factory-reset. The panel gesture depends on the thermostat model; minimal bridge firmware does not include this MCU integration.

See [Wi-Fi recovery](README.md#optional-bssid-lock-and-recovery) for timing, alternate automatic AP addresses and limitations, and [administration](README.md#administration-and-security) for password storage and downgrade compatibility.

### Saving settings

Saving the network form records the BSSID, credentials and extended fields together. The ESP alternates between two 4 KiB sectors. Before erasing the spare it rereads the active copy. At startup it selects the newest complete generation with a valid checksum. Loading a current image and saving unchanged settings need no sector erase. Migrating an older layout can require a write.

If a form reports a storage error, the device restores the previous form values in RAM and cancels the scheduled restart. A complete network save can recover from an ordinary write failure. A flash read error or an uncertain final write blocks further writes until reboot. After restarting, check which configuration actually loaded. Older firmware reads only the original sector and can see an earlier password or network configuration.

Administrator login uses expiring, boot-local Digest challenges with request-target and replay checks. Existing passwords and the optional login/recovery settings are unchanged. HTTP remains unencrypted.

### Controller readiness

[See Home while the controller starts](docs/interface.md#waiting-for-the-controller)

At startup the ESP waits for the required controller reports. It can show the manual target before the weekly program arrives. A scheduled target stays unavailable until both the clock and the program are ready. If the program is missing, the ESP asks for it every minute, including while Wi-Fi or MQTT is offline.

You can enter 5–35 °C for BHT periods or 10–35 °C for BAC periods. With a 0.1 °C step the controller's one-byte program format limits both to 25.5 °C. An existing panel value outside the editor's range can stay in its original slot while you change other periods. New values and copies must respect the limits.

If a page reports that the device is busy, close **Live WebLog** or another device tab and reload the page. The network form is displayed only when the complete form fits alongside the memory reserved for communication.

### Home controls

The center of the dial shows the current reading. The marker and **Target** show the selected setpoint. **Est.** marks calculated relay activity. **Refresh** reads the latest snapshot without discarding a draft. The age tells you when the browser read the snapshot. There is no continuous polling.

- Drag or tap the dial to preview a target. Release on the arc to send it once. Releasing in the center, in the bottom gap or well outside the ring cancels the gesture.
- Use the **−** and **+** buttons or edit the number, then press **Set target**. With the slider focused, use the arrows, Home or End. Press Escape before releasing the adjustment key to cancel.
- On a BHT, **Schedule** follows the program and **Manual** holds the selected target. A target sent while scheduled switches to manual. **Eco** lets the controller manage its own target. BAC profiles add system mode and fan speed.
- **Keypad lock** affects the physical panel. It leaves browser access available.
- Without JavaScript, edit the field and use **Set target** or the adjacent **Apply** button. Reload to check the controller's reply. Local controls work with MQTT and WebThings disabled.

**Resume schedule at next period** saves your preference for temporary manual holds. With it enabled, a powered thermostat in manual mode returns to the program when the local clock advances normally into a new period. OFF and ECO are preserved. Editing a program, resynchronizing the MCU or jumping the clock across a boundary does not by itself resume the program. Turn the option off to keep manual control, or choose Schedule to resume immediately. The next-period link shows the expected time and target once the clock and program are ready.

A draft shows when the target would expire. **Discard draft** removes it. Using the keypad lock or returning from settings preserves the draft in the same tab where browser storage is available.

**Confirmed** means the controller's reported value matches the request. **Device state differs** shows a different value from the controller. After **Outcome unknown**, choose **Check state** before making another change. Home reads the device again and drops a draft that already matches or belongs to an earlier boot. If the target changed elsewhere, it keeps the draft for comparison. No command is resent automatically.

[Preview a target](docs/interface.md#temperature-draft) · [Recover after a lost reply](docs/interface.md#lost-reply) · [ECO](docs/interface.md#eco-mode) · [Fan coil](docs/interface.md#fan-coil-controls) · [Missing reading](docs/interface.md#missing-reading)

<picture>
  <source media="(max-width: 640px)" srcset="docs/images/interface/home-mobile.webp">
  <img src="docs/images/interface/home.webp" width="696" alt="Heating from 18.5 °C toward 20 °C in manual mode, with a scheduled 17 °C at 14:00">
</picture>

### Weekly schedule

Open **Weekly schedule** on Home to jump to the next effective period. Each of the three groups has six start times and temperatures. **Day profile** previews 24 hours, including the previous day's final temperature. Group labels follow the configured start of the week. The preview uses the device time when you opened the editor.

- **Copy to** copies all six periods to one or both other groups. **Undo copy** is available until you edit a destination. **Go to field** focuses the first invalid entry, including one in a different group.
- Edits survive group changes. With session storage available, reopening the editor in the same tab lets you compare the latest values with your edits. **Restore draft** applies only the edited fields to the form. It never submits them. A change of profile makes the old draft review-only. **Discard draft** deletes the saved edits.
- If someone changes the program before you save, the ESP rejects the stale form with HTTP 409 and sends no write. Choose **Check program**, review the differences and decide which edits to keep. Without JavaScript the conflict page also offers a comparison.
- After sending, the editor reads the program back at most twice. **Program confirmed** means all 36 values match. If the response is lost, check the program before retrying. Without JavaScript, the sent page confirms transmission only. Reopen the schedule to verify it.

[Day profile](docs/interface.md#day-profile) · [Unsaved changes](docs/interface.md#unsaved-changes) · [Recover a draft](docs/interface.md#recover-a-draft) · [Copy and undo](docs/interface.md#copy-and-undo) · [Invalid time](docs/interface.md#invalid-start-time) · [Conflicting edits](docs/interface.md#program-conflict)

<picture>
  <source media="(max-width: 640px)" srcset="docs/images/interface/schedules-mobile.webp">
  <img src="docs/images/interface/schedules.webp" width="696" alt="Weekly schedule for days 1–5, with a 24-hour temperature profile and six editable start times and targets">
</picture>

### Resync thermostat

**Resync thermostat** in Home or **Live WebLog** opens a confirmation page. It restarts communication with the thermostat controller and requests its current state. It preserves the ESP8266 uptime, Wi-Fi, MQTT, thermostat settings and schedules. **Cancel** returns Home without starting the operation. Only **Confirm resync** submits the action.

<details>
<summary>Resync confirmation</summary>

<picture>
  <source media="(max-width: 640px)" srcset="docs/images/interface/resync-mobile.webp">
  <img src="docs/images/interface/resync.webp" width="696" alt="Resync thermostat confirmation with Confirm resync and Cancel">
</picture>

</details>

For integrations, `GET /thermostat_reinit` and a legacy `POST /thermostat_reinit` only display the confirmation. Execution requires `POST /save_thermostat_reinit` with `confirm=1` in the form body, under the existing authentication and CSRF policy. GET, a missing/invalid confirmation, or a query-string confirmation alone does not execute it.

On **Info**, an active Wi-Fi or MQTT problem appears above the detailed diagnostics. **Update firmware** compares the selected file size with the current upload limit. After a successful web upload the page checks for a new boot and displays the running version.

If the page opens but MQTT and NTP both show **Waiting for Wi-Fi**, the ESP8266 may still have an IP address while its Wi-Fi driver reports a failed connection. The thermostat tries to reconnect every 20 seconds. After three unsuccessful attempts with an IP still present at the next retry, it restarts the Wi-Fi station and reapplies the saved network settings. The recovery AP stays available if already open. Station retries pause during a firmware upload.

Allow about a minute for this recovery, then check **Info** again. A brief interruption of the web page is expected. **Resync thermostat** only restarts communication with the panel. If the network stays stuck, use **Restart device → Reboot** when no update is running. Check the Wi-Fi configuration if the problem recurs. **MQTT login rejected** is a separate broker response with a five-minute retry interval.

<details>
<summary>Firmware update screen</summary>

<picture>
  <source media="(max-width: 640px)" srcset="docs/images/interface/firmware-mobile.webp">
  <img src="docs/images/interface/firmware.webp" width="696" alt="Firmware update showing a selected gzip image that fits the available OTA space">
</picture>

[See the restart check after an upload](docs/interface.md#waiting-for-restart)

</details>

## 1. Connect to the WiFi Access Point of the Thermostat

* The thermostat becomes an Access Point when it's started first time after flashing with no configuration.
* The AccessPoint is named `WThermostat-xxxxxx`. Default password is `12345678`
* Use your Smartphone or any other WiFi Client with web browser and connect to the Thermostat.
* You'll get an IP Address by DHCP in Range 192.168.4.0/24

## 2. Connect to Thermostat GUI and Configure Network access

* After you are connected to the Thermostat's WiFi open `http://192.168.4.1` in a web browser
  * On Android Smartphones this Page opens automatically as a captive portal
* Go to 'Configure Network'
* Choose a unique **Hostname**, enter the exact **Network name** of the 2.4 GHz network and fill in **New Wi-Fi password**.
* If you don't use MQTT, clear **Support MQTT**, select **Save config and reboot** and wait for the device to reconnect.

<picture>
  <source media="(max-width: 640px)" srcset="docs/images/interface/network-mobile.webp">
  <img src="docs/images/interface/network.webp" width="696" alt="Wi-Fi and MQTT settings with stored passwords kept and Home Assistant discovery enabled">
</picture>

[See the BSSID and static IP fields](docs/interface.md#advanced-network-settings)

<a id="2-configure-mqtt-optional-and-hass-autodiscovery"></a>

## 3. Configure MQTT (optional) and Home Assistant discovery

* Open **MQTT** in **Network Configuration** and select **Support MQTT**.
* Enter **MQTT Server**, **MQTT port**, optional credentials and a **Base topic** unique to this device.
* Hostnames and MQTT usernames support up to 32 bytes; MQTT passwords and base topics support up to 64 bytes. Existing values and legacy configuration offsets are preserved during upgrades.
* Back up these values before downgrading: firmware without this extension cannot preserve values longer than its original field limits.
* To change the MQTT password, uncheck **Keep saved MQTT password** and enter the new value. Leave it checked to preserve the saved password; no placeholder value is used as a password command.
* Enable **Home Assistant discovery** if you use Home Assistant. The ESP publishes retained configuration after MQTT reconnects and after the [default Home Assistant birth message](https://www.home-assistant.io/integrations/mqtt/#birth-and-last-will-messages) (`online` on `homeassistant/status`). Repeated requests during the 1–3 second delay share one reply. The ESP schedules a state refresh one second after the last successful discovery write. Failed discovery attempts use increasing delays up to 30 seconds.
* On reconnect the ESP announces controller availability before reporting itself online. The climate entity, room and floor temperatures and both switches require the ESP and the controller. Network diagnostics only need the ESP. A refused MQTT login starts a five-minute retry delay that survives Wi-Fi interruptions.
* **Keypad lock** controls the physical panel. **Resume schedule at next period**, under **Configuration** on the MQTT device page, controls whether a manual hold returns to the program at the next period. The Home page and Home Assistant share this setting. Sending its current value again leaves flash untouched.
* Changing thermostat settings or the MQTT base topic updates the existing entities in place. If you rename the host, move brokers or disable discovery, keep the original broker connected and writable during the save so the thermostat can retire its old discovery topics. If it was offline, clear the old retained `homeassistant/<component>/<old_id>/config` topics on that broker with an empty retained payload. Use the exact topics for that thermostat.
* Select **Also publish each property separately** if another client needs single-value topics. Home Assistant works with this option off.
* Select **Save config and reboot** and wait for the device to reconnect.

### Home Assistant entities and messages

A BHT without a floor probe has six enabled entities by default. Keep the same device name and unique IDs to preserve entity history. Existing user choices about enabled entities remain in the Home Assistant registry.

| Entity | Source below the MQTT base topic | What it tells you |
| --- | --- | --- |
| Climate, room temperature | `stat/things/thermostat/properties` | BHT has Off, Heat and Auto. BAC has Off, Heat, Cool and Fan only, with scheduling as a preset. ECO appears as Away. |
| Keypad lock, resume schedule | Same thermostat state | Physical keypad and saved manual-hold behavior |
| Optional floor temperature | Same thermostat state | BHT with floor reporting enabled |
| Wi-Fi RSSI, IP address | `stat/things/network/properties` | Network status |
| MCU connection | `tele/mcu` | Controller readiness even when climate is unavailable |
| Reset reason, free heap | `stat/things/network/properties` | Reason for the last ESP restart and current free bytes |

The last three diagnostics are **disabled by default**. Enable them individually in **Settings → Devices & services → MQTT → Devices**. They reuse controller availability and the existing network report. The heap value is sampled before the next request and can differ from the reading on **Info**.

Clients should publish commands without retention. The ESP ignores MQTT deliveries marked `RETAIN` on `cmnd/#`, including empty ones, so an old setpoint does not run again on subscription. Under [MQTT 3.1.1 section 3.3.1.3](https://docs.oasis-open.org/mqtt/mqtt/v3.1.1/os/mqtt-v3.1.1-os.html) a broker clears that bit for live delivery to an existing subscription. A retained publish can therefore still take effect immediately. Retained discovery, state, availability and the Home Assistant birth message keep their normal behavior.

After a broker restart without persistence, Home Assistant can briefly show cached values. Wait for the next fresh state after discovery. A repeated identical configuration may leave stale device metadata in the registry. Confirm the installed version on **Info** and in the retained climate discovery payload before troubleshooting Home Assistant. [Discovery and state replay](https://www.home-assistant.io/integrations/mqtt/#mqtt-discovery) · [MQTT climate](https://www.home-assistant.io/integrations/climate.mqtt/)

## 4. Connect to Thermostat GUI again in your network

* After you select **Save config and reboot**, the thermostat restarts and tries to join the configured network.
* Now you have to find out the IP-Address of the device.
  * Try to open `http://<hostname>.<domainname>/` - if your router (DHCP+DNS) supports it. The Hostname is what you have configured before
  * Alternative: Connect to your router and check for the thermostat in Hostlist or check your DHCP-Server leases table
  * Alternative: After restart, the thermostat sends MQTT messages to topics 'devices/thermostat', 'devices/clock' and 'devices/logging' to let you know the IP and MQTT topic of the device. The json messages are looking like:

```json
{
  "url":"http://xxx.xxx.xxx.xxx/things/thermostat",
  "ip":"xxx.xxx.xxx.xxx",
  "topic":"<your_topic>/stat/things/thermostat"
}
```

* Open the webpage of the thermostat in your favorite browser `http://<device_ip>/`

<a id="3-configure-thermostat-device"></a>

## 5. Configure thermostat device

* Open **Settings & maintenance** on Home and choose **Configure Thermostat**.
* Choose your thermostat **model**. If Home shows **Controls paused**, an unknown model was loaded from storage. Use the link to select the model printed on your thermostat, check the other settings, save and restart. The panel keeps local control while the ESP waits for a valid profile.
* Select a physical relay input only on hardware already wired for it. GPIO 5 monitors heating. GPIO 4 monitors cooling on BAC only. With no wired input choose **No Hardware Hack**.
* **Relay State Calculation** uses the panel's deadband (BHT-002 option 2, BAC-002 option C), from 1 to 5 °C. A monitored input overrides estimation. A low heating input on a BAC cannot establish whether the cooler or fan is running. An unavailable action appears as unknown. In MQTT, `actionSource` identifies `gpio` or `estimate`.
* Choose if **floor sensor** values should be reported (enable if you have floor sensor connected and are running in 'AL'-Mode). See also next section
* Choose **workday and weekend** start in your region
* Select **Save config and reboot** and wait for the thermostat to restart.

<picture>
  <source media="(max-width: 640px)" srcset="docs/images/interface/thermostat-mobile.webp">
  <img src="docs/images/interface/thermostat.webp" width="696" alt="BHT heating profile with half-degree steps and a floor sensor">
</picture>

[Compare the BAC fan coil settings](docs/interface.md#fan-coil-settings)

### What the controller reports over serial

See [MCU protocol coverage](docs/mcu-coverage.md) for the commands seen on hardware, simulated cases and instructions for checking a different revision. UTC replies (`0x0c`) carry seven bytes. Local time (`0x1c`) includes an eighth byte for the weekday.

A thermostat reporting **MCU offline** can still have working Wi-Fi. On startup the ESP asks for the product ID, the working mode and a status report. A heating profile needs power, manual target, room temperature, schedule mode, ECO and keypad lock. A BAC profile also needs its system mode and fan speed. A controller restart clears these confirmations. The weekly program arrives separately.

| Data point | Heating (BHT) | Fan coil (BAC) | Remote access |
| --- | --- | --- | --- |
| `0x01` boolean | Power | Power | Read and set |
| `0x02` value | Manual target | Manual target | Read and set |
| `0x03` value | Measured temperature | Measured temperature | Read |
| `0x04` enum | Manual or scheduled | Manual or scheduled | Read and set |
| `0x05`, `0x06` booleans | ECO, keypad lock | ECO, keypad lock | Read and set |
| `0x65` / `0x68` raw | Weekly program, normally `0x65` | Weekly program, normally `0x68` | Read and edit after the first valid program |
| `0x66` value / enum | Floor temperature when enabled | Cool, heat or fan | Read on BHT, read and set on BAC |
| `0x67` enum | Followed sensor selection on the tested BHT-6000 Round | Auto, high, medium or low fan | Diagnostic on BHT, read and set on BAC |
| `0x68` boolean | Floor-temperature feature flag in the matching Tuya product profile | Same ID as the BAC program, different wire type | Read-only BHT diagnostic on Info |

The published schema for BHT product ID `IAYz2WK1th0cMLmL` lists ten data points. Captures at the ESP UART input of three BHT units contained all ten on each unit. During startup and two resynchronizations per unit, each MCU reported boolean `0x68` five times. One unit reported false and two reported true. The matching Tuya product record names the enum `0x67` `tempSwitch` and the boolean `0x68` `floortempFunction`. [Product schema](https://github.com/tuya-cloudcutter/tuya-cloudcutter.github.io/blob/master/devices/tuya-generic-bht-002gb-wifi-thermostat.json) · [Product property names](https://github.com/make-all/tuya-local/commit/de71237479)

On one **BHT-6000 Round** reporting MCU ID `IAYz2WK1th0cMLmL1.0.0`, the following reports followed changes to installer option 4. This unit had no external NTC connected. The three sensor options are described in the [BHT-6000 Round manufacturer guide](https://m.media-amazon.com/images/I/B1lCjdIZUcS.pdf).

| Option 4 on the panel | Enum `0x67` | Boolean `0x68` | Observation |
| --- | ---: | --- | --- |
| `In` (internal) | 0 | false | Same values before and after the `AL` test |
| `AL` (internal with floor limit) | 1 | true | Both changed back when `In` was restored |
| `Ou` (external) | 1 | true | The panel displayed FLOOR 69 °C and the MCU reported 69 °C as the active temperature |

On this unit the pair identifies the two settings that use an external input. Selecting between `AL` and `Ou` requires checking the panel. Neither flag establishes whether a probe is fitted or whether its reading is valid. Changing display option 7 or standby brightness C left both values unchanged. During a separate wired relay test, `0x67` also stayed constant through idle, heating and back to idle. Use wired feedback for relay activity on this revision. Other BHT variants may differ. On the BAC fan-coil profile `0x67` controls fan speed. The verbose log labels it `enum_x67` on heating units and `fanSpeed_x67` on fan coils. [Tuya Local mapping for BHT variants](https://github.com/make-all/tuya-local/blob/main/custom_components/tuya_local/devices/beca_bht002_thermostat_c.yaml)

**Info** shows the last raw readings and sensor flags received. On the BHT product above the ESP checks DP `03` against 0–100 and DP `66` against 0–198 in wire units. A value outside those ranges is exposed as `null`. A missing or invalid reading can therefore leave the calculated activity unknown even while communication with the MCU is online. Check the sensor and installer setting on the panel.

The ESP handles heartbeat (`0x00`), product and working mode (`0x01–02`), network state and pairing (`0x03–05`), commands, reports and status queries (`0x06–08`), and UTC/local time requests (`0x0c`, `0x1c`). A status report can contain several typed data points. The parser checks the length of every unit before applying any part of the report. An unrecognized unit inside a well-formed report leaves the other units usable. [Captured Beca messages](docs/MCU-Commands_own_overview.pdf) · [Tuya data point reporting](https://developer.tuya.com/en/docs/iot-device-dev/DP_WiFi?id=Kawmjgn3w3mem)

The BHT installer menu can raise the panel maximum to 45 °C. A BAC-1000 panel can lower its minimum to 5 °C. The ESP accepts those reported targets and programs. Remote commands use 5–35 °C for BHT and 10–35 °C for BAC. Program temperatures occupy one byte, so a controller using 0.1 °C steps can encode up to 25.5 °C per period.

The ESP checks all three groups of a reported program before replacing the previous one. Starts within each group can coincide. A final 00:00 can represent midnight at the end of that day. Earlier out-of-order starts leave the last confirmed program in use.

Sensor selection, calibration, protection thresholds and panel temperature limits are installer settings. The available serial captures establish no writable data points for these settings. Check their actual values on the panel. On the tested BHT-6000 Round, toggling installer option A changed the ECO boolean `0x05`. With A enabled and economy temperature B set to 19 °C, the only target reported by the MCU was the 18.5 °C manual target on `0x02`. The ESP displayed its heating ECO estimate of 20 °C. The firmware also uses an estimate of 26 °C for cooling. [BHT installer menu](docs/BHT-002-Manual-long.pdf) · [BAC installer menu](docs/BAC-1000-Manual.pdf)

### Capture UART on an installed thermostat

For temporary panel diagnostics, build the normal ESP8266 hardware profile with `BECA_PANEL_CAPTURE`. In your local `platformio_override.ini`, append `-DBECA_PANEL_CAPTURE` to the existing `[env:wthermostat]` build flags, preserving all other flags and sections. If this section has no `build_flags` entry, add the following line under it. Give the diagnostic image a distinct `[common]` `appversion` so you can identify it after upload.

```ini
build_flags = ${env.build_flags} ${release_size.flags} -DBECA_PANEL_CAPTURE
```

Build with `pio run -e wthermostat`. Keep the regular BIN and its checksum for restoration. The `wthermostat-debug` environment targets a development board and changes the serial port used by the thermostat.

On the diagnostic build, the Info page includes a boot ID, byte counts and the newest 1,024 RX and 512 TX bytes in hexadecimal. RX covers bytes read from the MCU before parsing. TX covers bytes accepted by the ESP serial driver. The UART error and overrun counters count detections of hardware/driver flags. A collector must poll often enough to overlap windows and start a new segment on a restart or discontinuity. Each direction preserves byte order. Timestamp physical actions separately when correlating the two directions. The rings live in RAM until restart.

Start the host collector before the first button press. Use the thermostat's address and a new output directory.

```sh
python arduino/capture_uart.py http://THERMOSTAT/info panel-capture --seconds 600 --interval 0.5
```

If administrator login is enabled, add `--username admin` and enter the thermostat password at the prompt. For unattended capture, supply the password through the `WTHERMOSTAT_PASSWORD` environment variable and use the same username option. Authenticated capture requires the final Info URL and stops on a redirect or rejected login.

The collector stops at the chosen duration or on Ctrl+C. Check the final `stopped` event and `saved_bytes` in `panel-capture/events.jsonl`. For each action, check for a new boot ID, a segment marked `gap`, `counter_reset` or `overlap_mismatch`, and increases in the UART error counters. A segment starting at a positive offset omits earlier bytes from that boot. Decode each segment separately with the tool below, using `--from-mcu` for RX and `--from-esp` for TX. Repeat the action if a gap or receive error spans the transition.

After testing, reinstall the saved regular BIN. Remove the diagnostic flag from your local override and restore your usual version before producing further normal builds.

### Decode a UART recording

For an independent trace, record both transmit lines separately at 9600 baud, 8N1. Keep the original acquisition with its timestamps. Export each direction as raw binary bytes, including checksums. Decode either or both files on the computer with Python 3.

```sh
python arduino/decode_uart.py --from-mcu mcu-tx.bin --from-esp esp-tx.bin > frames.jsonl
```

Each JSON line gives the sender and the byte offset within that sender's file. Valid frames keep their raw payload, including unknown commands. Commands 6 and 7 also list every data point with its numeric ID, wire type and raw value. The decoder flags noise, checksum failures, incomplete frames and malformed data-point boundaries. After a failed candidate it searches for the next header, so diagnostic offsets can overlap. An application WebSocket log omits checksums and may skip or shorten messages.

To identify a panel setting, record its initial value and the time of each change, change only that setting, then restore it and capture the return transition. Compare incoming reports, status-query replies and the actual panel reading. Keep model and MCU product ID with each trace. A panel setting can take effect locally without appearing on the UART.

### External Temperature Sensor

You can connect one external NTC temperature sensor (type 10K, 3950) to BHT-002 thermostats, for GB-Model it's included.
In settings menu of MCU (option 4) you can switch between internal (IN), external (OU) and All (AL). See [BHT-002-Manual.pdf](./docs/BHT-002-Manual-long.pdf).

* IN-Mode: MCU reports only temperature of internal sensor and uses it for thermostat room-temperature. Value "floorTemperature" shows 0.00, or last measured value of OU- or AL-Mode (even after restart or re-powering).
* OU-Mode: MCU reports only temperature of external sensor and uses it for thermostat room-temperature. WThermostat Values "temperature" and "floorTemperature" are the same (external sensor).
* AL-Mode: MCU reports both temperatures, uses internal sensor for room-temperature and external sensor for maximum floor temperature overheating protection. A connected, working external probe is required for a usable floor temperature.
  * It's not possible to change MCU behavior to other modes, e.g. using external temperature sensor to control relays and only display value of internal sensor is not possible.
  * See [Issue #27](https://github.com/fashberg/WThermostatBeca/issues/27) with Workaround by @IanAdd with Home Assistant controlled Heating/Idle state depending on floorTemperature
  * Hint: Long pressing the rightest button for 5 seconds (while device switched on) the displays shows external temperature.

<a id="4-configure-clock-settings"></a>

## 6. Configure clock settings

<details>
<summary>Clock settings</summary>

<picture>
  <source media="(max-width: 640px)" srcset="docs/images/interface/clock-mobile.webp">
  <img src="docs/images/interface/clock.webp" width="696" alt="Clock settings showing the NTP server and the two seasonal time rules">
</picture>

</details>

The ESP8266 queries the configured NTP server in the background when Wi-Fi connects and synchronizes every five minutes after a successful reply. A server outage leaves the thermostat serial interface responsive. The clock runs from its last accepted time for 48 hours. After that the firmware marks time invalid and waits for a new synchronization before sending time to the thermostat controller. **Info** shows the client state and the age of the last successful synchronization.

* Go to 'Configure clock'
* Modify 'NTP server' for time synchronization
* Modify 'Time zone' for time offset synchronisation depending on your location
  * Set Timezone to values -14:00 .. +14:00 for fixed timezone
  * Set Timezone to 99 for Daylight Saving
  * DST/STD: W,M,D,h,T
  W = week (0 = last week of month, 1..4 = first .. fourth)
  M = month (1..12)
  D = day of week (1..7 1 = sunday 7 = saturday)
  h = hour (0..23)
  T = timezone offset from UTC in minutes, positive east of UTC and negative west of UTC. Use the region's actual standard and daylight offsets.
  * It's adopted from <https://tasmota.github.io/docs/Commands/#timestd> - but you don't need the Hemisphere Setting (first number), its calculated
* Examples:

  | Region | Timezone | DST | STD | Explanation |
  | ---------- | ---------- | ----- | ----- | ---- |
  | UTC | 0 |  |  | Just UTC
  | Pacific/Honolulu | -10 |  |  | UTC-10:00 all year
  | Asia/Shanghai (Beijing time) | +8 |  | | UTC+08:00 all year
  | Europe/Berlin | 99 |  0,3,0,2,120 | 0,10,0,3,60 | DST from last Sunday in March at 2 o'clock with 2h Offset from UTC and ends at last sunday in October at 3 o clock with 1 hour offset during standard time
  | Europe/London | 99 |  0,3,0,1,60 | 0,10,0,2,0 | DST starts on the last Sunday in March at 01:00 GMT and ends on the last Sunday in October at 02:00 BST
  | America/New_York | 99 | 2,3,0,2,-240 | 1,11,0,2,-300 | DST starts on the second Sunday in March at 02:00 standard time and ends on the first Sunday in November at 02:00 daylight time
  | Australia/Sydney | 99 | 1,10,1,2,660 | 1,4,1,3,600 | DST from first Sunday in October at 2 o'clock with 11h Offset from UTC and ends at first sunday in April at 3 o clock with 10h offset during standard time

  Sunday may be written as `0` in legacy examples or `1` in the documented day numbering. Rules contain five fields; omit Tasmota's hemisphere field. Check current regional rules against the [IANA time zone database](https://www.iana.org/time-zones). Updating firmware does not replace your saved time rules.

<a id="5-troubleshooting"></a>

## Troubleshooting

### Wi-Fi works but MQTT is offline

Open **Info** over Wi-Fi and check **MQTT connection**. If the broker rejected the login, verify the username, password and broker permissions. The thermostat retries a rejected login after five minutes, even if Wi-Fi drops and reconnects during that interval. For other connection failures it retries after 30 seconds. Restoring the broker or correcting its credentials there requires no thermostat reboot.

<details>
<summary>MQTT login warning and device diagnostics</summary>

<picture>
  <source media="(max-width: 640px)" srcset="docs/images/interface/info-mqtt-mobile.webp">
  <img src="docs/images/interface/info-mqtt.webp" width="696" alt="Info showing MQTT login rejected and the Check MQTT settings link">
</picture>

<picture>
  <source media="(max-width: 640px)" srcset="docs/images/interface/info-mobile.webp">
  <img src="docs/images/interface/info.webp" width="696" alt="Device diagnostics after reconnection with network, memory, MCU and clock readings">
</picture>

</details>

The retained `<base>/tele/LWT` reports the MQTT connection. The separate `<base>/tele/mcu` reports whether the controller has provided a complete state. Check both when diagnosing an unavailable thermostat. During a broker outage you can still read the current state and programs through the local WebThings API while the thermostat is reachable over Wi-Fi.

At startup or after a controller reset, a power, schedule mode, economy mode or keypad report with a value other than 0 or 1 leaves the last value intact. The controller must send a valid report for that field before it can be marked ready.

### A device briefly disappears when heating stops

Before restarting the device, record **Uptime**, **Reset reason** and **Last MCU report** from **Info**. Compare these with the times of the last relay change, `tele/mcu` and `tele/LWT`. The reset reason describes the last boot. Repeated reports of that reason during the same boot do not count as additional resets. The broker may publish the old connection's will only when the new connection arrives.

Uptime reports the ESP8266 system counter. If it advances much faster than real time, save consecutive `stat/things/clock/properties` readings with their arrival times. The firmware cross-checks unexpected steps against the independent RTC. The MCU, clock, network retries and MQTT keepalive use the corrected time to keep their deadlines. Individual socket operations retain a separate raw timeout and can still fail early during a disturbance.

The clock requests an early publication of the raw uptime after a detected step. On ESP8266 with NONOS SDK 3.0.5, the standard and debug builds also check the alarm that schedules watchdog service. If the same alarm moves far into the future and the counter is advancing on a second pass, the firmware calls the SDK’s stop and restart functions back to back once. This restores the normal timeout. It skips recovery during a firmware upload. A stalled loop still triggers a reset.

A recurring reset warrants investigation. Record the reset reason, uptime, time of day and any relay transitions. A timer correction cannot prevent a power interruption.

### Logging

<details>
<summary>Logging settings and live messages</summary>

<picture>
  <source media="(max-width: 640px)" srcset="docs/images/interface/logging-mobile.webp">
  <img src="docs/images/interface/logging.webp" width="696" alt="Logging settings with separate levels for MQTT and the web log">
</picture>

For controller traffic, select **Verbose Messages** under **Web Log Mode** and save. **MQTT Log Mode** is independent and can stay disabled. Open **Live WebLog** (`/logging_weblog`) from **Settings &amp; maintenance**.

Look for **Connected** and a greeting with the active level. The log shows new messages only. The controller may send several reports together after a quiet interval. **Pause display** skips messages until you resume. If the box still says **Waiting for the live log script to load**, the page has not started the connection. Resyncing the controller will not fix a script load failure.

<picture>
  <source media="(max-width: 640px)" srcset="docs/images/interface/weblog-mobile.webp">
  <img src="docs/images/interface/weblog.webp" width="696" alt="Live log with example Wi-Fi, MQTT and controller messages">
</picture>

</details>

If anything went wrong set MQTT-Logging to "trace" and monitor with MQTT-Client:

```sh
mosquitto_sub  -h  <mqttserver> -v -t "<MQTT-TOPIC>/tele/log/#"
```

### Network Recovery

If you cannot access your device, try to switch to Access-Point mode:

* Power off the device by Pressing the button in the middle.
* Then press the "down" button (most right) for about 8 seconds.
* The Screen starts to blink and shows a WiFi-Icon.
* The thermostat is now an Access Point named `WThermostat-xxxxxx`. Default password is `12345678`
* On v1.25.0-labo.5 and later, you have five minutes to change network/login settings through this AP without the forgotten administrator password; existing settings are retained.
* Saving settings or pressing power button switches back to Station mode
