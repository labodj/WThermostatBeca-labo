# /// script
# requires-python = ">=3.11"
# dependencies = ["playwright==1.66.0"]
# ///
"""Render the documentation gallery offline from a standard build and demo data."""
import argparse
import os
import shutil
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

from browser_ui import ORIGIN, PROGRAM, MockDevice
from playwright.sync_api import expect, sync_playwright
from render_ui import ROOT, configured_version

# Map each screenshot to its HTTP fixture. Use real paths when a script depends
# on location.pathname, especially /firmware and /wifi.
SCENES = {
    "home": "/config", "home-draft": "/config", "home-reconnect": "/config",
    "home-eco": "/home-eco", "home-bac": "/home-bac", "home-wait": "/home-wait",
    "home-sensor": "/home-sensor", "maintenance": "/config",
    **{f"schedules{suffix}": PROGRAM for suffix in ("", "-profile", "-edit", "-restore", "-error", "-copy")},
    "schedules-conflict": "/submitted-preview",
    "network": "/wifi", "network-advanced": "/wifi-static",
    "thermostat": "/thermostat", "thermostat-bac": "/thermostat-bac",
    "clock": "/clock", "logging": "/logging", "weblog": "/logging_weblog",
    "info": "/info", "info-mqtt": "/info-login-rejected", "resync": "/thermostat_reinit",
    "firmware": "/firmware", "firmware-restart": "/saved-preview",
}
LIGHT = {"home-draft", "home-reconnect", "home-wait", "schedules-profile", "schedules-error",
         "schedules-restore", "network-advanced", "thermostat-bac", "info-mqtt", "firmware-restart"}
PNG = {"home", "home-mobile", "network", "thermostat", "clock", "schedules", "schedules-mobile"}


def prepare_scene(page, name, device, binary):
    route = SCENES[name]
    if name == "network-advanced":
        route = "/wifi"
        device.pages[route] = device.pages["/wifi-static"]
    elif name == "firmware-restart":
        route = "/firmware"
        device.pages[route] = device.pages["/saved-preview"]
        page.add_init_script("sessionStorage.setItem('ota-boot','preview-token')")
    elif name == "weblog":
        page.route_web_socket("**/wslog", lambda socket: socket.send(
            "Hello WebSocket Client #1\nShowing verbose logs and more severe messages.\n\n"
            "notice: WiFi: Station connected, IP: 192.0.2.10\nnotice: Connected to MQTT server.\n"
            "notice: Subscribing to Topic thermostat/living-room/cmnd/#\n"
            "trace: commandCharsToSerial: 55 aa 00 08 00 00, ChckSum 0x07\n"
            "verbose: MCU: actualTemperature_x03;55 aa 01 07 00 08 03 02 00 04 00 00 00 25"))
    page.goto(ORIGIN + route)

    if name in {"home-draft", "home-reconnect"}:
        page.locator("#target").fill("21.5")
        page.locator("#target").blur()
        if name == "home-reconnect":
            device.fail = True
            page.locator("button[value=targetTemperature]").click()
            expect(page.get_by_text("Check state", exact=True)).to_be_visible()
    elif name in {"home-wait", "maintenance"}:
        page.locator(".tools").evaluate("el => el.open = true")
        if name == "maintenance":
            page.locator(".tools details").evaluate("el => el.open = true")
    elif name == "schedules-profile":
        page.locator(".schedule-view details").evaluate("el => el.open = true")
    elif name in {"schedules-edit", "schedules-restore"}:
        page.locator("[name=w4t]").fill("19.5")
        page.locator("[name=w5h]").fill("18:00")
        page.locator("[name=w5h]").blur()
        if name == "schedules-restore":
            page.reload()
            expect(page.locator(".recovery")).to_contain_text("Unsaved draft")
    elif name == "schedules-error":
        page.locator("[name=w4h]").fill("11:30")
        page.locator("[name=w4h]").blur()
        expect(page.locator("[aria-invalid=true]").first).to_be_visible()
    elif name == "schedules-copy":
        page.get_by_role("button", name="Copy to").click()
        expect(page.get_by_text("Undo copy", exact=True)).to_be_visible()
    elif name == "schedules-conflict":
        expect(page.locator("table:not(#conflict) tr")).to_have_count(3)
    elif name == "network":
        page.locator("#mqtt").evaluate("el => el.open = true")
    elif name == "network-advanced":
        page.locator("details").first.evaluate("el => el.open = false")
        page.locator("details", has_text="Advanced network settings").evaluate("el => el.open = true")
    elif name == "weblog":
        page.wait_for_function("document.querySelector('#t1').value.includes('ChckSum')")
    elif name == "firmware":
        page.locator("input[type=file]").set_input_files({
            "name": "wthermostat-demo.bin.gz", "mimeType": "application/gzip",
            "buffer": binary.with_suffix(".bin.gz").read_bytes(),
        })
        expect(page.get_by_role("status")).to_contain_text("Fits")
    elif name == "firmware-restart":
        expect(page.get_by_text("Waiting for restart…", exact=True)).to_be_visible()


def capture_view(browser, binary, name, mobile, folder, output):
    stem = name + ("-mobile" if mobile else "")
    # Native model and workweek selectors elide long labels on small phones.
    phone_width = 480 if name.startswith("thermostat") else 390
    width = phone_width if mobile else 900
    device = MockDevice(demo_image=binary.stat().st_size)
    page = browser.new_page(viewport={"width": width, "height": 844}, locale="en-GB",
                            device_scale_factor=2 if mobile else 1.5, is_mobile=mobile, has_touch=mobile,
                            color_scheme="light" if name in LIGHT else "dark", service_workers="block")
    page.set_default_timeout(5000)
    page.on("pageerror", lambda error: device.errors.append(str(error)))
    page.route("**/*", device.handle)
    try:
        prepare_scene(page, name, device, binary)
        page.mouse.move(1, 1)
        page.evaluate("async () => {await document.fonts.ready; scrollTo(0,0)}")
        # Give sticky Save controls their natural position in full-page captures.
        height = page.locator("main").evaluate("el => Math.ceil(el.getBoundingClientRect().bottom)")
        page.set_viewport_size({"width": width, "height": height})
        assert page.evaluate("document.documentElement.scrollWidth") == width, stem
        png = folder / f"{stem}.png"
        page.screenshot(path=png, full_page=True, animations="disabled", caret="hide")
        assert not device.errors, (stem, device.errors)
        assert len(device.posts) == int(name == "home-reconnect"), stem
    finally:
        page.close()
    webp = folder / f"{stem}.webp"
    subprocess.run(["cwebp", "-quiet", "-lossless", "-m", "6", png, "-o", webp], check=True)
    subprocess.run(["magick", "compare", "-metric", "AE", png, webp, "null:"],
                   check=True, stderr=subprocess.PIPE)
    shutil.copyfile(webp, output / webp.name)
    if stem in PNG:
        shutil.copyfile(png, output / png.name)
    print(f"{stem} {width}x{height}")


def capture_gallery():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True, help="Destination for WebP and linked PNG files")
    args = parser.parse_args()
    args.output.mkdir(exist_ok=True, parents=True)
    binary = ROOT / "build_output/firmware" / f"wthermostat-{configured_version()}.bin"
    chrome = shutil.which("google-chrome-stable") or shutil.which("google-chrome") or shutil.which("chromium")
    with sync_playwright() as pw, TemporaryDirectory() as tmp:
        browser = pw.chromium.launch(
            executable_path=chrome, args=["--disable-background-networking", "--no-first-run", "--lang=en-GB"],
            env={**os.environ, "LC_ALL": "en_US.UTF-8", "LANG": "en_US.UTF-8", "LANGUAGE": "en_GB"},
        )
        for name in SCENES:
            for mobile in (False, True):
                capture_view(browser, binary, name, mobile, Path(tmp), args.output)
        browser.close()


if __name__ == "__main__":
    capture_gallery()
