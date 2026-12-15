# /// script
# requires-python = ">=3.11"
# dependencies = ["playwright==1.66.0"]
# ///
"""Exercise compiled assets in Playwright. All traffic stays in a mock route."""
import argparse
import gzip
import re
import shutil
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

from playwright.sync_api import expect, sync_playwright
from render_ui import ROOT, render_pages

ORIGIN = "http://thermostat.invalid"
PROGRAM = "/thermostat_schedules"


def load_pages(*, demo_image=0):
    pages = (render_pages(demo_image=demo_image, largest_heap_block=19856, free_heap=20400)
             if demo_image else render_pages())
    header = ROOT / ".pioenvs/wthermostat/generated/web_assets_gz.h"
    assets = dict(re.findall(r"(\w+)_GZ\[\] PROGMEM = \{([\d,]+)\}", header.read_text()))
    for name, uri in [("PAGE_CSS", "/css"), ("HOME_JS", "/home.js"), ("PAGE_JS", "/js"),
                      ("SCHEDULE_JS", "/program.js"), ("WEBLOG_JS", "/therm-live.js")]:
        pages[uri] = gzip.decompress(bytes(map(int, assets[name].split(",")))).decode()
    return pages


class MockDevice:
    """Supply real rendered forms and change only the controller's answers."""

    def __init__(self, *, demo_image=0):
        self.pages = load_pages(demo_image=demo_image)
        self.home = self.pages["/config"]
        self.program = self.pages[PROGRAM]
        self.posts = []
        self.pending = 0
        self.fail = False
        self.conflict = False
        self.reads = 0
        self.errors = []

    def handle(self, route):
        url = urlsplit(route.request.url)
        path = url.path
        if url.hostname != "thermostat.invalid":
            self.errors.append(f"unexpected remote asset {path}")
            return route.abort()
        if route.request.method == "POST":
            body = {k: v[0] for k, v in parse_qs(route.request.post_data, keep_blank_values=True).items()}
            self.posts.append((path, body))
            if self.fail:
                return route.abort()
            if self.conflict:
                return route.fulfill(status=409)
            if path == "/save_control":
                if body["apply"] == "targetTemperature":
                    self.home = re.sub(r"(id='target'.*? value=')[\d.]+", r"\g<1>" + body["targetTemperature"], self.home)
                return route.fulfill(status=202)
            if path == "/save_thermostat_schedules":
                self.program = re.sub(r'(name="([wau][1-6][ht])"[^>]+value=")[^"]+',
                                      lambda m: m[1] + body[m[2]], self.program)
                return route.fulfill(status=200, body="Sent")
            self.errors.append(f"unexpected POST {path}")
            return route.abort()
        if path == "/favicon.ico":
            return route.fulfill(status=204)
        if path not in self.pages:
            self.errors.append(f"unexpected route {path}")
            return route.abort()
        content = self.pages[path]
        if path in ("/config", PROGRAM):
            self.reads += 1
            if self.pending:
                self.pending -= 1
                content = self.pages["/home-pending"]
            else:
                content = self.home if path == "/config" else self.program
        kind = "text/css" if path == "/css" else "text/javascript" if path.endswith("js") else "text/html"
        route.fulfill(status=200, content_type=kind + "; charset=utf-8", body=content)


def exercise_home(page, device):
    page.goto(ORIGIN + "/config")
    dial = page.locator(".dial")
    box = dial.bounding_box()
    status = page.locator(".fresh span")
    target = page.locator("#target")
    start = len(device.posts)
    # A real touch on the 3 o'clock position, then a keyboard adjustment.
    page.touchscreen.tap(box["x"] + .93 * box["width"], box["y"] + .5 * box["height"])
    expect(status).to_have_text("Confirmed")
    assert len(device.posts) == start + 1 and device.posts[-1][1]["apply"] == "targetTemperature"
    value = float(target.input_value())
    assert 29.5 <= value <= 30.5
    device.pending = 1
    reads = device.reads
    slider = page.get_by_role("slider")
    slider.focus()
    page.keyboard.down("ArrowLeft")
    assert len(device.posts) == start + 1
    page.keyboard.up("ArrowLeft")
    expect(status).to_have_text("Confirmed", timeout=5500)
    expect(target).to_have_value(str(value - .5).removesuffix(".0"), timeout=5500)
    expect(slider).to_be_focused()
    assert device.reads == reads + 2 and len(device.posts) == start + 2
    # A lost response must not trigger a retry or unlock stale controls.
    device.fail = True
    page.get_by_role("button", name="Decrease setpoint").click()
    page.locator("button[value=targetTemperature]").click()
    expect(status).to_contain_text("Outcome unknown")
    assert len(device.posts) == start + 3
    assert page.locator(".dashboard form").evaluate("e => e.inert")
    device.fail = False
    page.locator(".fresh a").click()
    expect(page.locator(".fresh a")).to_have_text("Refresh")
    assert not page.locator(".dashboard form").evaluate("e => e.inert")
    assert len(device.posts) == start + 3
    print("PASS touch, keyboard, bounded delayed confirmation, dropped response and read-only recovery")


def exercise_schedule(page, device):
    for example, stored, invalid in (("/schedules-high", "42.5", "40"), ("/schedules-low", "7.5", "9")):
        page.goto(ORIGIN + example)
        page.locator('[name="w1h"]').fill("06:45")
        save = page.locator(".editor [type=submit]")
        expect(save).to_be_enabled()
        temperature = page.locator('[name="w1t"]')
        expect(temperature).to_have_value(stored)
        temperature.fill(invalid)
        expect(save).to_be_disabled()
        expect(page.get_by_role("status")).to_contain_text("Keep the original")
        temperature.fill(stored)
        expect(save).to_be_enabled()
        page.get_by_role("button", name="Discard", exact=True).click()
    page.goto(ORIGIN + PROGRAM)
    target = page.locator('[name="w1t"]')
    target.fill("22.5")
    page.get_by_role("button", name="Copy to").click()
    page.get_by_role("button", name="Undo copy").click()
    page.reload()
    expect(page.locator(".recovery")).to_contain_text("Unsaved draft")
    # Firefox may otherwise restore an edit as if supplied by the controller.
    expect(target).to_have_value("20.0")
    page.get_by_role("button", name="Restore draft").click()
    expect(target).to_have_value("22.5")
    device.program = re.sub(r'(name="w1t"[^>]+value=")[^"]+', r'\g<1>21.5', device.program)
    page.reload()
    expect(page.locator(".recovery")).to_contain_text("Controller changed")
    expect(target).to_have_value("21.5")
    expect(page.locator(".recovery")).to_contain_text("21.5 → 22.5")
    page.get_by_role("button", name="Restore draft").click()
    start = len(device.posts)
    device.pending = 1
    page.locator(".editor [type=submit]").click()
    expect(page.get_by_role("status")).to_have_text("Program confirmed", timeout=5500)
    assert len(device.posts) == start + 1
    assert len([k for k in device.posts[-1][1] if re.fullmatch(r"[wau][1-6][ht]", k)]) == 36
    page.reload()
    expect(page.locator(".recovery")).to_have_count(0)
    expect(target).to_have_value("22.5")
    for conflict in (True, False):
        device.conflict, device.fail = conflict, not conflict
        target.fill("23")
        page.locator(".editor [type=submit]").click()
        expect(page.get_by_role("status")).to_have_text("Program changed" if conflict else "Outcome unknown")
        expect(page.locator(".editor [type=submit]")).to_be_disabled()
        page.get_by_role("link", name="Check program").click()
        expect(page.locator(".recovery")).to_contain_text("22.5 → 23")
        page.get_by_role("button", name="Discard draft").click()
        expect(target).to_have_value("22.5")
    assert len(device.posts) == start + 3
    print("PASS draft recovery, concurrent changes, complete program readback, HTTP 409 and lost POST")


def check_asset_filters(files, requests):
    """Check first-party URLs against each local list without changing the browser."""
    try:
        from adblock import Engine, FilterSet
    except ImportError as error:
        raise SystemExit("--filters requires the optional adblock package. See tests/README.md.") from error

    assets = sorted((kind, url) for kind, url in requests
                    if kind in ("script", "stylesheet", "image", "websocket"))
    hits = []
    for path in files:
        rules = FilterSet(debug=True)
        rules.add_filters(path.read_text(encoding="utf-8").splitlines())
        engine = Engine(rules)
        for kind, url in assets:
            decision = engine.check_network_urls(url, ORIGIN, kind)
            if decision.matched:
                hits.append(f"{path.name} blocks {url} ({decision.filter})")
    if hits:
        raise AssertionError("\n".join(hits))
    print(f"PASS {len(assets)} local asset and WebSocket URLs against {len(files)} filter lists")


def audit_pages(browser, device, axe, filters=()):
    count = 0
    findings = []
    sample = "verbose: MCU: actualTemperature_x03"
    requests = set()

    def show_log_sample(socket):
        requests.add(("websocket", socket.url))
        socket.send(sample)

    for scripted in (True, False):
        context = browser.new_context(java_script_enabled=scripted, reduced_motion="reduce",
                                      viewport={"width": 390, "height": 844}, has_touch=True,
                                      is_mobile=browser.browser_type.name != "firefox")
        context.route("**/*", device.handle)
        page = context.new_page()
        page.route_web_socket("**/wslog", show_log_sample)
        if filters:
            page.on("request", lambda r: requests.add((r.resource_type, r.url)))
        page.on("pageerror", lambda error: device.errors.append(str(error)))
        for theme in ("light", "dark"):
            page.emulate_media(color_scheme=theme)
            for path, content in device.pages.items():
                if not content.startswith("<!DOCTYPE") or path.endswith("-preview") or path == "/home-pending":
                    continue
                page.goto(ORIGIN + path)
                if scripted and path == "/logging_weblog":
                    expect(page.locator("#t1")).to_have_value(re.compile(re.escape(sample)))
                if scripted and path in ("/home-high", "/home-low"):
                    raw = "45.0" if path == "/home-high" else "5.0"
                    expect(page.get_by_role("slider")).to_have_attribute("aria-valuetext", raw + " °C")
                    expect(page.locator(".dial-ring circle")).to_be_hidden()
                    expect(page.locator(".confirmed")).to_contain_text(raw)
                if path == "/home-sensor":
                    arc = page.locator(".dial").evaluate("e => getComputedStyle(e).getPropertyValue('--arc')")
                    assert arc.strip() == "0deg"
                for width in (320, 390, 1280):
                    page.set_viewport_size({"width": width, "height": 844})
                    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"), (path, width)
                    if scripted and width == 390 and page.locator(".program").count():
                        box = page.locator(".program").bounding_box()
                        assert box["y"] + box["height"] <= 844, (path, box)
                    count += 1
                page.set_viewport_size({"width": 390, "height": 844})
                if scripted and axe:
                    page.add_script_tag(content=axe)
                    failures = page.evaluate("""async () => (await axe.run(document,{runOnly:{type:'tag',
                        values:['wcag2a','wcag2aa','wcag21a','wcag21aa','wcag22aa']}})).violations
                        .map(v=>[v.id,v.nodes.map(n=>n.target)])""")
                    if failures:
                        findings.append((theme, path, failures))
        if not scripted:
            page.goto(ORIGIN + "/config")
            expect(page.locator('select[name="mode"]')).to_be_visible()
            expect(page.locator('button[value="targetTemperature"]')).to_be_enabled()
        context.close()
    assert not findings, findings
    if filters:
        check_asset_filters(filters, requests)
    print(f"PASS {count} page/size/theme/script combinations" + (" with axe-core" if axe else ""))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--browser", choices=("chromium", "firefox", "webkit"), default="chromium")
    parser.add_argument("--axe", type=Path, help="Local path to axe.min.js for WCAG checks")
    parser.add_argument("--filters", type=Path, nargs="+", help="Local ABP-format lists to check (optional adblock package)")
    args = parser.parse_args()
    with sync_playwright() as pw:
        if args.browser == "chromium":
            chrome = shutil.which("google-chrome-stable") or shutil.which("google-chrome") or shutil.which("chromium")
            browser = pw.chromium.launch(executable_path=chrome,
                                         args=["--disable-background-networking", "--no-first-run"])
        else:
            browser = getattr(pw, args.browser).launch()
        print(args.browser, browser.version)
        device = MockDevice()
        audit_pages(browser, device, args.axe.read_text() if args.axe else None, args.filters)
        assert not device.posts, "Page views must never write to the thermostat"
        context = browser.new_context(viewport={"width": 390, "height": 844}, has_touch=True,
                                      is_mobile=args.browser != "firefox")
        context.route("**/*", device.handle)
        page = context.new_page()
        page.on("pageerror", lambda error: device.errors.append(str(error)))
        page.on("dialog", lambda dialog: dialog.accept())
        exercise_home(page, device)
        exercise_schedule(page, device)
        assert not device.errors, device.errors
        browser.close()


if __name__ == "__main__":
    main()
