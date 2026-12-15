# Desktop and mobile screenshots

Select any image for the full-size view. These examples use the firmware’s own pages, local assets and simulated readings from `Living-room`. The theme follows the system setting. Desktop width is 900 CSS pixels. Phone width is 390 pixels, or 480 on **Configure Thermostat** to show the full native selector labels. On narrow phones, open the selector to read a long option. [Rebuild the gallery](../tests/README.md#screenshots).

[Home and controls](#home-and-controls) · [Weekly schedule](#weekly-schedule) · [Device settings](#device-settings) · [Diagnostics and updates](#diagnostics-and-updates)

[Setup instructions](../Configuration.md) · [Project overview](../README.md)

## Home and controls

[Heating controls](#heating-controls) · [Temperature draft](#temperature-draft) · [Lost reply](#lost-reply) · [ECO mode](#eco-mode) · [Fan coil controls](#fan-coil-controls) · [Waiting for the controller](#waiting-for-the-controller) · [Missing reading](#missing-reading) · [Settings and maintenance](#settings-and-maintenance)

### Heating controls

The room is at 18.5 °C and the relay is heating toward a manual target of 20 °C. With **Resume schedule at next period** on, the next normal transition at 14:00 will restore the scheduled 17 °C.

<a href="images/interface/home.webp"><img src="images/interface/home.webp" width="486" align="top" alt="Heating controls on desktop"></a>
<a href="images/interface/home-mobile.webp"><img src="images/interface/home-mobile.webp" width="210" align="top" alt="Heating controls on mobile"></a>

### Temperature draft

Editing the number previews 21.5 °C. Select **Set 21.5 °C** to send it or **Discard draft** to return to 20 °C. Dragging the dial sends the change when you release it.

<a href="images/interface/home-draft.webp"><img src="images/interface/home-draft.webp" width="486" align="top" alt="Temperature draft on desktop"></a>
<a href="images/interface/home-draft-mobile.webp"><img src="images/interface/home-draft-mobile.webp" width="210" align="top" alt="Temperature draft on mobile"></a>

### Lost reply

When the result of a command is unknown, **Check state** reads the device again before another change.

<a href="images/interface/home-reconnect.webp"><img src="images/interface/home-reconnect.webp" width="486" align="top" alt="Lost reply on desktop"></a>
<a href="images/interface/home-reconnect-mobile.webp"><img src="images/interface/home-reconnect-mobile.webp" width="210" align="top" alt="Lost reply on mobile"></a>

### ECO mode

The panel manages the target while ECO is on. The manual temperature controls disappear.

<a href="images/interface/home-eco.webp"><img src="images/interface/home-eco.webp" width="486" align="top" alt="ECO mode on desktop"></a>
<a href="images/interface/home-eco-mobile.webp"><img src="images/interface/home-eco-mobile.webp" width="210" align="top" alt="ECO mode on mobile"></a>

### Fan coil controls

A BAC in cooling mode shows the room at 25.5 °C, the target at 23 °C and the fan at medium speed.

<a href="images/interface/home-bac.webp"><img src="images/interface/home-bac.webp" width="486" align="top" alt="Fan coil controls on desktop"></a>
<a href="images/interface/home-bac-mobile.webp"><img src="images/interface/home-bac-mobile.webp" width="210" align="top" alt="Fan coil controls on mobile"></a>

### Waiting for the controller

Home keeps **Settings & maintenance** available while it waits for the controller to report its state.

<a href="images/interface/home-wait.webp"><img src="images/interface/home-wait.webp" width="486" align="top" alt="Waiting for the controller on desktop"></a>
<a href="images/interface/home-wait-mobile.webp"><img src="images/interface/home-wait-mobile.webp" width="210" align="top" alt="Waiting for the controller on mobile"></a>

### Missing reading

A dash and **Check sensor** replace the temperature when the controller has no valid reading. A wired relay can still report heating independently.

<a href="images/interface/home-sensor.webp"><img src="images/interface/home-sensor.webp" width="486" align="top" alt="Missing room reading with measured relay activity on desktop"></a>
<a href="images/interface/home-sensor-mobile.webp"><img src="images/interface/home-sensor-mobile.webp" width="210" align="top" alt="Missing room reading with measured relay activity on mobile"></a>

### Settings and maintenance

Expand the menu below **Weekly schedule** to reach setup, logs and diagnostics. Expand **Restart device** to reveal the **Reboot** button.

<a href="images/interface/maintenance.webp"><img src="images/interface/maintenance.webp" width="486" align="top" alt="Settings and maintenance on desktop"></a>
<a href="images/interface/maintenance-mobile.webp"><img src="images/interface/maintenance-mobile.webp" width="210" align="top" alt="Settings and maintenance on mobile"></a>

[Back to top](#desktop-and-mobile-screenshots)

## Weekly schedule

[Weekday program](#weekday-program) · [Day profile](#day-profile) · [Unsaved changes](#unsaved-changes) · [Recover a draft](#recover-a-draft) · [Copy and undo](#copy-and-undo) · [Invalid start time](#invalid-start-time) · [Program conflict](#program-conflict)

### Weekday program

Select a day group to edit six periods. The graph starts with the temperature carried over from the previous day.

<a href="images/interface/schedules.webp"><img src="images/interface/schedules.webp" width="486" align="top" alt="Weekday program on desktop"></a>
<a href="images/interface/schedules-mobile.webp"><img src="images/interface/schedules-mobile.webp" width="210" align="top" alt="Weekday program on mobile"></a>

### Day profile

Expand **Day profile** to see how the program covers a full day. At 12:34 on Tuesday the scheduled temperature is 19 °C.

<a href="images/interface/schedules-profile.webp"><img src="images/interface/schedules-profile.webp" width="486" align="top" alt="Day profile on desktop"></a>
<a href="images/interface/schedules-profile-mobile.webp"><img src="images/interface/schedules-profile-mobile.webp" width="210" align="top" alt="Day profile on mobile"></a>

### Unsaved changes

The draft raises the fourth target to 19.5 °C and moves the fifth start to 18:00. **Save 2 changes** sends both edits together.

<a href="images/interface/schedules-edit.webp"><img src="images/interface/schedules-edit.webp" width="486" align="top" alt="Unsaved changes on desktop"></a>
<a href="images/interface/schedules-edit-mobile.webp"><img src="images/interface/schedules-edit-mobile.webp" width="210" align="top" alt="Unsaved changes on mobile"></a>

### Recover a draft

After reloading the same tab, compare the unsaved values with the controller’s program. **Restore draft** puts only the edited fields back in the form. Review the result before saving. **Discard draft** leaves the controller’s program unchanged.

<a href="images/interface/schedules-restore.webp"><img src="images/interface/schedules-restore.webp" width="486" align="top" alt="Recovering two unsaved changes on desktop"></a>
<a href="images/interface/schedules-restore-mobile.webp"><img src="images/interface/schedules-restore-mobile.webp" width="210" align="top" alt="Recovering two unsaved changes on mobile"></a>

### Copy and undo

Copying weekdays to Saturday updates the draft. **Undo copy** restores the destination while its copied values are still untouched.

<a href="images/interface/schedules-copy.webp"><img src="images/interface/schedules-copy.webp" width="486" align="top" alt="Copy and undo on desktop"></a>
<a href="images/interface/schedules-copy-mobile.webp"><img src="images/interface/schedules-copy-mobile.webp" width="210" align="top" alt="Copy and undo on mobile"></a>

### Invalid start time

Period 4 starts at 11:30, before period 3 at 12:00. **Go to field** focuses the time that needs correction.

<a href="images/interface/schedules-error.webp"><img src="images/interface/schedules-error.webp" width="486" align="top" alt="Invalid start time on desktop"></a>
<a href="images/interface/schedules-error-mobile.webp"><img src="images/interface/schedules-error-mobile.webp" width="210" align="top" alt="Invalid start time on mobile"></a>

### Program conflict

A stale form submitted through the browser receives HTTP 409. This comparison page shows only the two differences until you expand the table. In the interactive editor, **Check program** reloads current values for review alongside your saved draft.

<a href="images/interface/schedules-conflict.webp"><img src="images/interface/schedules-conflict.webp" width="486" align="top" alt="Program conflict on desktop"></a>
<a href="images/interface/schedules-conflict-mobile.webp"><img src="images/interface/schedules-conflict-mobile.webp" width="210" align="top" alt="Program conflict on mobile"></a>

[Back to top](#desktop-and-mobile-screenshots)

## Device settings

[Wi-Fi and MQTT](#wi-fi-and-mqtt) · [Advanced network settings](#advanced-network-settings) · [Heating settings](#heating-settings) · [Fan coil settings](#fan-coil-settings) · [Clock](#clock) · [Logging levels](#logging-levels)

### Wi-Fi and MQTT

The network form keeps both saved passwords and enables Home Assistant discovery. Use your own device name and MQTT base topic.

<a href="images/interface/network.webp"><img src="images/interface/network.webp" width="486" align="top" alt="Wi-Fi and MQTT on desktop"></a>
<a href="images/interface/network-mobile.webp"><img src="images/interface/network-mobile.webp" width="210" align="top" alt="Wi-Fi and MQTT on mobile"></a>

### Advanced network settings

Expand the advanced section for the optional access point lock, static address, gateway and DNS servers. The addresses shown here are examples.

<a href="images/interface/network-advanced.webp"><img src="images/interface/network-advanced.webp" width="486" align="top" alt="Advanced network settings on desktop"></a>
<a href="images/interface/network-advanced-mobile.webp"><img src="images/interface/network-advanced-mobile.webp" width="210" align="top" alt="Advanced network settings on mobile"></a>

### Heating settings

The BHT example uses 0.5 °C steps, a floor probe and a Monday to Friday workweek. Match these settings to the panel.

<a href="images/interface/thermostat.webp"><img src="images/interface/thermostat.webp" width="486" align="top" alt="Heating settings on desktop"></a>
<a href="images/interface/thermostat-mobile.webp"><img src="images/interface/thermostat-mobile.webp" width="210" align="top" alt="Heating settings on mobile"></a>

### Fan coil settings

The BAC profile adds cooling and ventilation. This example uses a calculated relay state and no floor probe.

<a href="images/interface/thermostat-bac.webp"><img src="images/interface/thermostat-bac.webp" width="486" align="top" alt="Fan coil settings on desktop"></a>
<a href="images/interface/thermostat-bac-mobile.webp"><img src="images/interface/thermostat-bac-mobile.webp" width="210" align="top" alt="Fan coil settings on mobile"></a>

### Clock

The clock uses an NTP server and two seasonal time rules. See the [clock settings](../Configuration.md#6-configure-clock-settings) for regional examples.

<a href="images/interface/clock.webp"><img src="images/interface/clock.webp" width="486" align="top" alt="Clock on desktop"></a>
<a href="images/interface/clock-mobile.webp"><img src="images/interface/clock-mobile.webp" width="210" align="top" alt="Clock on mobile"></a>

### Logging levels

The web log displays trace messages while MQTT only receives warnings and more serious events.

<a href="images/interface/logging.webp"><img src="images/interface/logging.webp" width="486" align="top" alt="Logging levels on desktop"></a>
<a href="images/interface/logging-mobile.webp"><img src="images/interface/logging-mobile.webp" width="210" align="top" alt="Logging levels on mobile"></a>

[Back to top](#desktop-and-mobile-screenshots)

## Diagnostics and updates

[Live log](#live-log) · [Device diagnostics](#device-diagnostics) · [MQTT login rejected](#mqtt-login-rejected) · [Resync thermostat](#resync-thermostat) · [Firmware update](#firmware-update) · [Waiting for restart](#waiting-for-restart)

### Live log

**Live WebLog** shows the connection status and active web log level first. This example uses **Verbose Messages** to show Wi-Fi and MQTT events, a controller query and a room temperature report. **Pause display** skips incoming messages until you resume.

<a href="images/interface/weblog.webp"><img src="images/interface/weblog.webp" width="486" align="top" alt="Live log on desktop"></a>
<a href="images/interface/weblog-mobile.webp"><img src="images/interface/weblog-mobile.webp" width="210" align="top" alt="Live log on mobile"></a>

### Device diagnostics

Open **Info** to check connectivity, free memory, the last reset, controller readiness and clock synchronization. The thermostat section distinguishes relay input from estimated activity and includes the ages of recent reports.

<a href="images/interface/info.webp"><img src="images/interface/info.webp" width="486" align="top" alt="Device diagnostics on desktop"></a>
<a href="images/interface/info-mobile.webp"><img src="images/interface/info-mobile.webp" width="210" align="top" alt="Device diagnostics on mobile"></a>

### MQTT login rejected

The warning above the table links to MQTT settings. Check the broker login and permissions. The thermostat waits five minutes before retrying after an authentication rejection.

<a href="images/interface/info-mqtt.webp"><img src="images/interface/info-mqtt.webp" width="486" align="top" alt="MQTT login rejected on desktop"></a>
<a href="images/interface/info-mqtt-mobile.webp"><img src="images/interface/info-mqtt-mobile.webp" width="210" align="top" alt="MQTT login rejected on mobile"></a>

### Resync thermostat

**Confirm resync** requests a fresh report from the controller. **Cancel** returns to Home without issuing the request.

<a href="images/interface/resync.webp"><img src="images/interface/resync.webp" width="486" align="top" alt="Resync thermostat on desktop"></a>
<a href="images/interface/resync-mobile.webp"><img src="images/interface/resync-mobile.webp" width="210" align="top" alt="Resync thermostat on mobile"></a>

### Firmware update

The file picker compares the selected image size with the available OTA space. **Fits** refers to size only. [Verify the release checksum](../README.md#upgrade-an-existing-thermostat) before uploading.

<a href="images/interface/firmware.webp"><img src="images/interface/firmware.webp" width="486" align="top" alt="Firmware update on desktop"></a>
<a href="images/interface/firmware-mobile.webp"><img src="images/interface/firmware-mobile.webp" width="210" align="top" alt="Firmware update on mobile"></a>

### Waiting for restart

After the upload succeeds, the browser checks for a restart. Confirm the running version on **Info** if the connection drops.

<a href="images/interface/firmware-restart.webp"><img src="images/interface/firmware-restart.webp" width="486" align="top" alt="Waiting for restart on desktop"></a>
<a href="images/interface/firmware-restart-mobile.webp"><img src="images/interface/firmware-restart-mobile.webp" width="210" align="top" alt="Waiting for restart on mobile"></a>

[Back to top](#desktop-and-mobile-screenshots)
