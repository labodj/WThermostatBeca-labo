# Flashing Thermostat Guide

## Notice

Back up the original firmware before replacing it. Flashing changes the software on the ESP8266 Wi-Fi module. A separate controller runs the thermostat and communicates with the ESP8266 over a serial connection. The supported settings and commands depend on the controller model.

## Choose your way

If the device already runs WThermostat-Labo, open **Update firmware** in its web interface and upload the normal image. After the restart, open **Info** to verify the version and MCU initialization, then check the setpoint and schedules. Keep power connected through the restart. The bootloader needs power while installing the new image.

For a first installation, choose the method that matches the installed firmware and module.

1. For compatible legacy Tuya firmware, see the compatibility note in Option 1.
2. For a first installation or a failed boot, see [manual flashing](#option-2-flashing-device-manually). Start with a full backup.
3. Uploading WThermostat if you already have installed tasmota or another Free Firmware

### What an update replaces

The web updater accepts the release BIN or its gzip equivalent. The first 4 KiB contain `eboot`. The current bootloader compares this sector and rewrites it if it changed. The application starts at `0x01000` and includes the Arduino core, SDK code and radio initialization table. The first-stage loader is in chip ROM. Neither OTA nor a serial flash can change that ROM or the thermostat's separate controller.

The [current 1 MiB layout](pio/wthermostat.flash.1m.ld) also runs on larger modules. In **Info**, **IDE Flash Size** describes the address map and **Real Flash Size** describes the chip to back up. On a 2 MiB chip the second MiB lies outside this build's map.

| Offset in the current layout | Purpose | Effect of a normal update |
|---|---|---|
| `0x00000–0xF9FFF` | Loader, application and OTA staging space | The updater stages the file here. At restart, the loader installs it at address zero. |
| `0xFA000–0xFBFFF` | Two 4 KiB settings sectors | Preserved. The firmware can subsequently migrate or save settings. |
| `0xFC000–0xFCFFF` | Device-specific RF calibration | Managed by the SDK. |
| `0xFD000–0xFFFFF` | System parameters | Managed by the SDK. |

Age alone is no reason to erase these sectors. A serial write of the same BIN normally leaves them intact too. For a device that boots, use OTA. Keep a stable power supply throughout installation. A power cut during copying can leave the ESP unable to boot even with both settings sectors intact.

[Arduino OTA process](https://arduino-esp8266.readthedocs.io/en/latest/ota_updates/readme.html#update-process-memory-view) · [Loader copy logic](https://github.com/esp8266/Arduino/blob/dd92b0685c3acadb0bf6ed7b9b20ec43178a753f/bootloaders/eboot/eboot.c#L143-L238) · [SDK partition setup](https://github.com/esp8266/Arduino/blob/dd92b0685c3acadb0bf6ed7b9b20ec43178a753f/cores/esp8266/core_esp8266_main.cpp#L464-L539)

## Download pre-built binaries

Use the normal and minimal images from the same release of this fork. [WThermostat-Labo releases](https://github.com/labodj/WThermostatBeca-labo/releases).

## Option 1: Use tuya-convert

---

### NOTE

:warning: **Nearly all devices are now shipped with a new Firmware which cannot be upgraded Over The Air with non-tuya-servers.**
 In this case you have to use Option 2 (opening and then soldering or using the pogo-adapter).

If you start tuya-convert procedure and the WiFi Icon on the device starts blinking very fast while talking to your tuya-convert, then it seems you have to new Firmware. You will see no error in the console, but you will get this messages in your logfile:

#### Logfile: tuya-convert/scripts/smarthack-psk.log

```log
could not establish sslpsk socket: [SSL: DECRYPTION_FAILED_OR_BAD_RECORD_MAC] de
cryption failed or bad record mac (_ssl.c:1056)
```

Links Regarting new Tuya-Firmware:

- <https://github.com/ct-Open-Source/tuya-convert/wiki/Collaboration-document-for-PSK-Identity-02>
- <https://github.com/klausahrenberg/WThermostatBeca/issues/114#issuecomment-691165619>

---

### Tuya Convert - only for devices with old Tuya-Firmware

This method does not require any kind of soldering or disassembly of the device.
You should be able to flash (maybe only older) Beca Thermostats (BHT-002 and BHT-6000 also) with [tuya-convert](https://github.com/ct-Open-Source/tuya-convert).

You need Linux and a supported WiFi-Device which can be set to WiFi-Access-Point-Mode to run tuya-convert. Also Ubuntu running from USB stick works fine, or using a Raspberry works also great, but you need LAN, a 2nd WiFi or a Local-HDMI-Console to access the RasPi (because WiFi is used exclusively by tuya-convert).

Steps to flash device running pre 2020 tuya-firmware using tuya-convert:

1. Prepare Tuya-Convert, see <https://github.com/ct-Open-Source/tuya-convert#procedure>

2. Download the wthermostat-1.xx-fas.bin binary from <https://github.com/fashberg/WThermostatBeca/releases> and place it in the ```/files/``` folder before starting the flash procedure.

3. Connect device to 230 Volt

4. Press Power Off Button (middle button)

5. Press and Hold most right key until WiFi Icon starts to blink

6. Device is now in tuya-update mode - start now ``sudo ./start_flash.sh``

Video of this procedure: <https://youtu.be/fqfghJqnK_8>

### Restore original Firmware

Restoring a raw dump requires a serial connection. A 1 MiB dump covers the entire chip only on a 1 MiB module. Check the physical capacity before relying on an old backup.
See: <https://github.com/ct-Open-Source/tuya-convert/issues/113>

## Option 2: Flashing device manually

**Electrical safety.** A wall thermostat may carry mains voltage and separately powered circuits. Have a qualified person isolate all supplies, prevent reconnection and verify absence of voltage before opening it. Keep the low-voltage module isolated from the mains and field wiring throughout serial work. Disconnect the programmer and reassemble the unit before restoring mains power.

Use a stable 3.3 V supply and a [3.3 V UART](https://docs.espressif.com/projects/esptool/en/latest/esp8266/esptool/serial-connection.html). Standard RS-232 and 5 V logic can damage the module. Some USB adapters cannot supply the peak current. Check the [power supply guidance](https://docs.espressif.com/projects/esptool/en/latest/esp8266/troubleshooting.html) before relying on the adapter's regulator. The thermostat controller can also [interfere with serial traffic](https://github.com/fashberg/WThermostatBeca/issues/115).

### 2.1. Check your device

Compatible devices look inside like this. On the top left you can see the ESP8266 module (TYWE3S)

![Thermostat WiFi inside](docs/images/bac-002-wifi-inside.jpg)

The following picture shows an BHT-002GA with _NO WIFI__ - no chance to flash or to enhance.
See my detailed diagnosis on this at [Diagnose Can we add WiFi to Non-WiFi Thermostat bac-002.pdf](./docs/Diagnose%20Can%20we%20add%20WiFi%20to%20Non-Wifi%20Thermostat%20bac-002.pdf), this document also show a little bit about communication between MCU und ESP.
![Thermostat no WiFi inside](docs/images/bac-002-no-wifi-inside.jpg)

### 2.2. Connection to device for flashing

Start with the adapter unplugged and the supply off. Disconnect the front panel from the thermostat's power board and all field wiring. Check the module marking before using the pin numbers below. The photo shows a [Tuya TYWE3S](https://developer.tuya.com/en/docs/iot/wifie3smodule?id=K9605ua1cx9tv) viewed from the component side, antenna at the top. A different module can have a different pinout.

![TYWE3S with antenna at the top, TX and RX at the upper right, VCC and GND at the bottom](docs/images/Flashing_Tywe3S_Detail.jpg)

**Before attaching TX**, check for a second driver on the ESP's RX line. The front panel MCU shares the UART on some boards and may receive power through the module. If another output can drive this line, isolate it using the wiring for that specific board or stop. Do not join two outputs or assume that a reset pad on the Wi-Fi module controls the panel MCU.

Use short leads and a [regulated 3.3 V supply rated for at least 500 mA](https://docs.espressif.com/projects/esp-techpedia/en/latest/esp-friends/get-started/try-firmware/try-firmware-hardware/esp8266.html), with extra capacity for any other powered components. The serial adapter needs just **GND, TX and RX**. Verify 3.3 V logic before connecting it. Wire labels and directions take precedence over the colors in the photo.

| Connection | TYWE3S pad | What to check |
|---|---|---|
| Adapter GND and supply negative | 9 · GND | Common reference for the isolated bench circuit |
| Adapter TXD → module RXD0 | 15 · RXD0 | Second pad down on the right |
| Adapter RXD ← module TXD0 | 16 · TXD0 | Top right |
| External +3.3 V | 8 · VCC | Bottom left. Leave the adapter's power pins disconnected |
| Temporary jumper to GND | 12 · GPIO0 | Fifth pad down on the right. Hold low at power-up or reset |
| Enable | 3 · EN | Must be high at 3.3 V |
| Boot straps | 10 · GPIO15 and 11 · GPIO2 | GPIO15 low, GPIO2 pulled high. Never tie GPIO2 directly to VCC, as it can become an output |
| Optional reset | 1 · RST | Normally high. Momentarily pull low to reset the ESP |

The panel may already provide EN and the boot resistors. Verify the levels before adding any jumpers. Leave DTR and RTS disconnected for manual reset. Power down before altering any wiring. Never leave a powered UART driving an unpowered module.

#### Self made ESP Pogo Adapter

Direct connection without soldering?

That is possible using a self-printed Pogo Adapter. There are some ready to use products called "IC Test Clip" from 3M and other manufactures, but they are all only for 2,54 mm/0.1 inch chips. ESP8266 has 2mm raster. I could not find anything suitable for ESP Chips.

Then I have found this one DIY-Version: <https://www.thingiverse.com/thing:4547369>

Here are some pictures flashing with my self-3d-printed ESP-Pogo-Adapter:

![esp-pogo-adapter-flash-1](docs/images/esp-pogo-adapter-flash-1.jpg)

![esp-pogo-adapter-flash-2](docs/images/esp-pogo-adapter-flash-2.jpg)

![esp-pogo-adapter-flash-3](docs/images/esp-pogo-adapter-flash-3.jpg)

Accessories I have used:

- PINS with Spring <https://www.amazon.de/gp/product/B0147W4DEA>
- Clamp to Fix Adapter (no really necessary, but better): <https://www.amazon.de/gp/product/B0001P19O0>
- 1mm drill to widen the holes: (my print was not accurate enough for 1mm holes) <https://www.amazon.de/gp/product/B06XG1FY8P>

#### Right Serial Adapter

Use one **3.3 V USB-to-TTL UART**. The serial port for the ESP boot ROM is separate from the AVR programming interface.

| Adapter | Connection |
|---|---|
| Silicon Labs CP2102 | Use GND, TXD and RXD. Confirm the board's signal levels. The [original CP2102 regulator](https://www.silabs.com/documents/public/data-sheets/CP2102-9.pdf#page=9) is rated for 100 mA total, including the chip. Leave 3V3, 5V and VBUS open. |
| Pololu USB AVR Programmer v2.1 | Use the [USB-to-TTL serial header and serial port](https://www.pololu.com/docs/0J67/6). Set [Regulator mode](https://www.pololu.com/docs/0J67/7) to 3.3 V and disable VCC output. Leave A, B, VCC, VBUS and the AVR ISP connector unused. [Pololu limits VCC output to 80 mA](https://www.pololu.com/docs/0J67/8). |
| FT232RL, CH340 or PL2303 board | Check the specific board and its jumper settings. A jumper may switch only the power pin and leave TX at 5 V. Use the same separate supply and three serial leads. |

#### Enter the ROM loader

1. With the temporary GPIO0 jumper in place and the logic levels checked, power the isolated 3.3 V circuit and connect the USB adapter. The ESP samples GPIO0 at reset for [serial download mode](https://docs.espressif.com/projects/esptool/en/latest/esp8266/advanced-topics/boot-mode-selection.html).
2. Select the adapter's TTL serial port. Close any serial monitor first. If a command cannot synchronize, briefly pull RST low with GPIO0 still low, then retry the read-only chip check. Check the power supply, EN, boot straps and UART contention before attempting any write.
3. After the backups and any verified write, unplug USB and switch off the bench supply. Remove the GPIO0 jumper so the next reset boots from flash.

The older FT232RL setup below illustrates the physical connection. Follow the pin table and separate supply arrangement above.

![Flash connection with a DSD TECH SH-U09C2](docs/images/flashing2.jpg)

### 2.3. Check the chip

The examples use the project's [esptool 4.11](https://github.com/espressif/esptool/blob/v4.11.0/docs/en/esptool/basic-commands.rst) in a Linux shell. Change the port and use a separate private folder for each device. Keep the ESP in download mode during backup and verification so that the application cannot change settings between reads.

```sh
umask 077
PORT=/dev/ttyUSB0
esptool.py --chip esp8266 --port "$PORT" --after no_reset flash_id
```

Record the reported identity and physical flash size. Stop if the chip, size or supply is uncertain.

### 2.4. Back up the entire module

Read the flash twice. The backups can contain private Wi-Fi and MQTT credentials. Keep them offline and use each backup only with its original module.

```sh
esptool.py --chip esp8266 --port "$PORT" --after no_reset read_flash --flash_size detect 0 ALL before.bin
esptool.py --chip esp8266 --port "$PORT" --after no_reset read_flash --flash_size detect 0 ALL second.bin
wc -c before.bin second.bin
cmp before.bin second.bin && sha256sum before.bin second.bin
```

Each file must match the **physical** capacity, for example 2,097,152 bytes for 2 MiB or 1,048,576 bytes for 1 MiB. Stop if the reads differ, either command failed, or the sizes disagree. Retain the verified backup even after extracting settings.

### 2.5. Recover an existing WThermostat-Labo installation

Use the normal uncompressed `.bin` for the installed layout. Verify its checksum against the release. Set `IMAGE` to that file. Keep its header's 1 MiB map even on a larger chip. The write erases the sectors covered by the image. Skip the separate whole-chip erase when recovering an installation.

```sh
IMAGE=./wthermostat-1.28.6.bin
esptool.py --chip esp8266 --port "$PORT" --after no_reset write_flash --flash_size keep 0x0 "$IMAGE"
esptool.py --chip esp8266 --port "$PORT" --after no_reset verify_flash 0x0 "$IMAGE"
```

For a first conversion from unrelated firmware, a clean install may require erasing previous data. Keep the original backup first. A whole-chip erase removes settings, radio data and any contents beyond the mapped 1 MiB.

#### Check the saved settings offline

For an existing **two-sector** installation using the layout above, the following commands extract both copies from the backup and compare them with the chip before normal boot.

```sh
dd if=before.bin of=settings.bin bs=4096 skip=250 count=2 status=none
wc -c settings.bin
esptool.py --chip esp8266 --port "$PORT" --after no_reset verify_flash 0xFA000 settings.bin
```

Expect 8,192 bytes. Keep both sectors together. Either sector can contain the newest valid record. A byte match confirms preservation only. At boot the [settings reader](lib/WAdapter/WAdapter/WSettingsFlash.h) checks record generations and CRCs, and a migration or a later save can legitimately change the bytes.

#### When to investigate the radio data

Repeated failures to initialize Wi-Fi at boot may justify an isolated test after checking power and the network. The pinned core's [`eraseConfig()`](https://github.com/esp8266/Arduino/blob/dd92b0685c3acadb0bf6ed7b9b20ec43178a753f/cores/esp8266/Esp.cpp#L527-L538) targets the four SDK sectors starting at `0xFC000` for this layout. It also removes system parameters. This is a separate, destructive diagnostic operation. It is unnecessary for ordinary updates and may leave the device unreachable. Avoid applying those offsets to other layouts. Never copy calibration or settings from a different module.

After verification, disconnect the serial adapter and release the programming straps. Restore normal power only after safe reassembly. Check firmware version, MCU initialization, Wi-Fi, MQTT, time, target and weekly schedule. For a failed application recovery, keep the full backup and verify the chip identity and layout before restoring any data.

## Option 3: Flashing on top of Tasmota or other Free Firmware

If you already have tasmota installed or any other free ESP alternative you can upgrade easily using the "Firmware Upgrade" function.
If you get "Upload Failed - Not compatible" you have to set the following option in tasmota console before you start the upgrade:
```SetOption78 1```

All tasmota settings, including network configuration, will get lost! The Thermostat becomes an AP and you just have to reconfigure as described in [Configuration.md](Configuration.md).

If you upgrade from Klaus Ahrenbergs WThermostat all network settings will be kept on Firmware Upgrade, but not thermostat-settings.

### Not Enough Space

If the normal firmware does not fit, upload the minimal image first, then upload the normal image from the same release. The minimal image can save Wi-Fi settings on a fresh device or with the current network layout. If it reports that legacy network settings need migration, upload the normal image before changing those settings. The normal image migrates the thermostat and network settings together.

### Back to tasmota

Unhappy? On top of WThermostat you can directly flash ``tasmota.bin`` or ``tasmota.bin.gz`` or probably any other ESP firmware.

Hint: Do *not* flash ``tasmota-minimal.bin`` to WThermostat! If you do so you will not be able to access ore reconfigure the device. Use instead ``tasmota-lite.bin`` if space is getting too small.

## After the Upgrade

If you have installed WThermostat you have to configure it - see [Configuration.md](Configuration.md).
