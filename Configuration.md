# Configuration of Thermostat

This document describes the first configuration steps after flashing of firmware. The firmware supports MQTT messaging and
Mozilla Webthings. Both can be running parallel.

Steps are in general:

1. Connect to the WiFi Access Point of the Thermostat
2. Connect to Thermostat GUI and Configure Network access
3. Configure MQTT (optional)
4. Connect to Thermostat GUI again in your network
5. Configure thermostat device (model selection)
6. Configure clock settings

## Login, Wi-Fi passwords and recovery

With v1.25.0-labo.5 and later, administrative access normally uses **admin** and the saved Wi-Fi password. Initial setup is available before Wi-Fi credentials exist. You can disable **Require administrator login** in Network Configuration; MQTT credentials are separate.

Wi-Fi passwords may contain 8–63 bytes, including spaces and punctuation, or exactly 64 hexadecimal digits. HTTP Digest declares UTF-8 for non-ASCII passwords; your access point must accept the same bytes. Leave **Keep saved WiFi password** checked when changing other settings. To replace the password, uncheck it and enter the new value. An open Wi-Fi network requires administrator login to be disabled. Stored passwords are not sent back in the page source.

AP fallback is enabled once when upgrading from older settings and subsequently follows your saved choice. It opens an AP after a persistent Wi-Fi failure, or a persistent gateway failure with static IP, while keeping station reconnection enabled. It does not open on every healthy boot. An automatic recovery AP keeps administrator authentication enabled.

If you forget the administrator password, use the **Wi-Fi setup function on the thermostat panel**. The thermostat MCU sends this request to the ESP8266 over UART; no extra ESP buttons are required. On supported controllers, this opens an AP-only recovery window for five minutes at `http://192.168.4.1`, with AP key `12345678`. Access through that AP can change network/login settings without the forgotten login. Disable the login requirement while retaining the saved Wi-Fi password, or enter replacement credentials, then save. Configuration is not factory-reset. The panel gesture depends on the thermostat model; minimal bridge firmware does not include this MCU integration.

See [Wi-Fi recovery](README.md#optional-bssid-lock-and-recovery) for timing, alternate automatic AP addresses and limitations, and [administration](README.md#administration-and-security) for password storage and downgrade compatibility.

### Saving settings

A network save includes the BSSID, credentials and extended fields in one configuration image. Device forms also save as a batch. The ESP8266 alternates between two sectors and validates each image with a CRC. If power goes out while saving, the next boot loads the newest complete image. Reading a current configuration or saving an identical image requires no sector erase. Migrating an older layout can require a write.

If a form reports a storage error, the device restores the previous form values in RAM and cancels the scheduled restart. A complete network save can recover from an ordinary write failure. A flash read error or an uncertain final write blocks further writes until reboot. After restarting, check which configuration actually loaded. Older firmware reads only the original sector and can see an earlier password or network configuration.

Administrator login uses expiring, boot-local Digest challenges with request-target and replay checks. Existing passwords and the optional login/recovery settings are unchanged. HTTP remains unencrypted.

### Resync thermostat

If the controller's schedule report is lost at startup, the ESP requests it again once per minute until it arrives, even while Wi-Fi or MQTT is offline. The schedules page accepts edits once it has received the program. The minimum is 5 °C on the BHT heating profile and 10 °C on the BAC fan-coil profile. Period temperatures use one byte on the controller, so the maximum is 25.5 °C with a 0.1 °C step and 35 °C with a 0.5 or 1 °C step.

If a page reports that the device is busy, close Live WebLog or another device tab and reload the page. The network form is displayed only when the complete form fits alongside the memory reserved for communication.

**Resync thermostat** in Home or Live WebLog opens a confirmation page. It restarts communication with the thermostat controller and requests its current state; it does not restart the ESP8266 or erase Wi-Fi, MQTT, thermostat settings or schedules. **Cancel** returns Home without starting the operation. Only **Confirm resync** submits the action.

For integrations, `GET /thermostat_reinit` and a legacy `POST /thermostat_reinit` only display the confirmation. Execution requires `POST /save_thermostat_reinit` with `confirm=1` in the form body, under the existing authentication and CSRF policy. GET, a missing/invalid confirmation, or a query-string confirmation alone does not execute it.

## 1. Connect to the WiFi Access Point of the Thermostat

* The thermostat becomes an Access Point when it's started first time after flashing with no configuration.
* The AccessPoint is named `WThermostat-xxxxxx`. Default password is `12345678`
* Use your Smartphone or any other WiFi Client with web browser and connect to the Thermostat.
* You'll get an IP Address by DHCP in Range 192.168.4.0/24

## 2. Connect to Thermostat GUI and Configure Network access

* After you are connected to the Thermostat's WiFi open `http://192.168.4.1` in a web browser
  * On Android Smartphones this Page opens automatically as a captive portal
* Go to 'Configure Network'
* Fill out 'Hostname/Idx' (unique id of your choice), 'WiFi SSID' (only 2.4G, Name is case sensitive), 'Password' for WiFi
* If you don't want to use MQTT, press 'Save Configuration' and wait for reboot of device.

![Network configuration](docs/images/interface/network.png)

<a id="2-configure-mqtt-optional-and-hass-autodiscovery"></a>

## 3. Configure MQTT (optional) and Home Assistant discovery

* Stay at page 'Network configuration'
* Select checkbox 'Support MQTT', web page will extend
* Fill out 'MQTT Server', 'MQTT User' (optional), 'MQTT password' (optional) and 'MQTT topic'
* Hostnames and MQTT usernames support up to 32 bytes; MQTT passwords and base topics support up to 64 bytes. Existing values and legacy configuration offsets are preserved during upgrades.
* Back up these values before downgrading: firmware without this extension cannot preserve values longer than its original field limits.
* To change the MQTT password, uncheck **Keep saved MQTT password** and enter the new value. Leave it checked to preserve the saved password; no placeholder value is used as a password command.
* If you are using Home Assistant then check "Support Autodiscovery for Home Assistant using MQTT".
* Home Assistant receives retained discovery on MQTT reconnect and after its default `homeassistant/status` birth message (`online`). Each thermostat staggers its reply by 1–3 seconds and replays state afterwards. The climate entity and keypad switch require both the ESP and the thermostat controller to be online. Wi-Fi diagnostics only require the ESP.
* Changing thermostat settings or the MQTT base topic updates the existing entities in place. If you rename the host, move brokers or disable discovery, keep the original broker connected and writable during the save so the thermostat can retire its old discovery topics. If it was offline, clear the old retained `homeassistant/<component>/<old_id>/config` topics on that broker with an empty retained payload. Use the exact topics for that thermostat.
* For some other Smart Home Server (e.g. OpenHAB) optionally check "Send all values also as single values via MQTT" (then you don't have to parse JSON-Strings from summarized output).
* Press 'Save Configuration' and wait for reboot of device.

## 4. Connect to Thermostat GUI again in your network

* After you have pressed "Save configuration" the thermostat reboots and tries to connect to the configured network
* Now you have to find out the IP-Address of the device.
  * Try to open `http://<hostname>.<domainname>/` - if your router (DHCP+DNS) supports it. The Hostname is what you have configured before
  * Alternative: Connect to your router and check for the thermostat in Hostlist or check your DHCP-Server leases table
  * Alternative: After restart, the thermostat sends MQTT messages to topics 'devices/thermostat', 'devices/clock' and 'devices/logging' to let you know the IP and MQTT topic of the device. The json messages are looking like:

```json
{
  "url":"http://xxx.xxx.xxx.xxx/things/thermostat",
  "ip":"xxx.xxx.xxx.xxx",
  "topic":"<your_topic>/[cmnd|stat|tele]/things/thermostat"
}
```

* Open the webpage of the thermostat in your favorite browser `http://<device_ip>/`

<a id="3-configure-thermostat-device"></a>

## 5. Configure thermostat device

* Go to 'Configure device'
* Choose your thermostat **model**
* Choose, if heating or cooling **relay monitor hardware hack** should be enabled. Hardware modification necessary to work, see <https://github.com/klausahrenberg/WThermostatBeca/issues/17#issuecomment-552078026>
* **Relay State Calculation** estimates the relay state from the measured temperature. Enter the deadband configured on the thermostat panel (BHT-002 option 2, BAC-002 option C). The firmware accepts 1–5 °C. A hardware relay monitor reads the relay directly and ignores this setting.
* Choose if **floor sensor** values should be reported (enable if you have floor sensor connected and are running in 'AL'-Mode). See also next section
* Choose if the thermostat should **switch back from manual heating mode** to schedule mode at the next scheduled period change
* Choose **workday and weekend** start in your region
* Press 'Save Configuration' and wait for reboot of device.

![Thermostat configuration](docs/images/interface/thermostat.png)

### External Temperature Sensor

You can connect one external NTC temperature sensor (type 10K, 3950) to BHT-002 thermostats, for GB-Model it's included.
In settings menu of MCU (option 4) you can switch between internal (IN), external (OU) and All (AL). See [BHT-002-Manual.pdf](./docs/BHT-002-Manual-long.pdf).

* IN-Mode: MCU reports only temperature of internal sensor and uses it for thermostat room-temperature. Value "floorTemperature" shows 0.00, or last measured value of OU- or AL-Mode (even after restart or re-powering).
* OU-Mode: MCU reports only temperature of external sensor and uses it for thermostat room-temperature. WThermostat Values "temperature" and "floorTemperature" are the same (external sensor).
* AL-Mode: MCU reports both temperatures, uses internal sensor for room-temperature and external sensor for maximum floor temperature overheating protection. Values "temperature" and "floorTemperature" are both valid with its measured values.
  * It's not possible to change MCU behavior to other modes, e.g. using external temperature sensor to control relays and only display value of internal sensor is not possible.
  * See [Issue #27](https://github.com/fashberg/WThermostatBeca/issues/27) with Workaround by @IanAdd with Home Assistant controlled Heating/Idle state depending on floorTemperature
  * Hint: Long pressing the rightest button for 5 seconds (while device switched on) the displays shows external temperature.

<a id="4-configure-clock-settings"></a>

## 6. Configure clock settings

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

The retained `<base>/tele/LWT` reports the MQTT connection. The separate `<base>/tele/mcu` reports whether the controller has provided a complete state. Check both when diagnosing an unavailable thermostat. During a broker outage you can still read the current state and programs through the local WebThings API while the thermostat is reachable over Wi-Fi.

At startup or after a controller reset, a power, schedule mode, economy mode or keypad report with a value other than 0 or 1 leaves the last value intact. The controller must send a valid report for that field before it can be marked ready.

### Logging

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
