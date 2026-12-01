"""Pack the browser assets into flash at build time (no runtime compression)."""
from pathlib import Path
from shutil import which
from subprocess import run
from firmware_gzip import compress

Import("env")

root = Path(env.subst("$PROJECT_DIR"))
terser = root / "ui/node_modules/terser/bin/terser"
node = which("node")
optimize_js = node and terser.is_file()
if not optimize_js:
    print("Web assets: run npm ci --prefix ui --ignore-scripts for smaller JavaScript")
assets = {"PAGE_CSS": "style.css", "PAGE_JS": "common.js",
          "SCHEDULE_JS": "schedules.js", "WEBLOG_JS": "weblog.js"}
arrays = []
for name, filename in assets.items():
    source = (root / "ui" / filename).read_bytes()
    variants = [source]
    if name == "PAGE_JS":
        # Both profiles keep one cached JS request. The recovery image needs only the basic forms.
        variants.append(source + (root / "ui/dial.js").read_bytes() + (root / "ui/home.js").read_bytes())
        arrays.append("#ifdef MINIMAL\n")
    for index, variant in enumerate(variants):
        if index:
            arrays.append("#else\n")
        if optimize_js and filename.endswith(".js"):
            # Inline form handlers call globals by name. Shorten local bindings only.
            variant = run([node, str(terser), "--compress", "passes=2", "--mangle"],
                          input=variant, stdout=-1, check=True).stdout
        data = compress(variant)
        arrays.append(f"static const uint8_t {name}_GZ[] PROGMEM = {{{','.join(map(str, data))}}};\n")
    if len(variants) > 1:
        arrays.append("#endif\n")
directory = Path(env.subst("$BUILD_DIR")) / "generated"
directory.mkdir(parents=True, exist_ok=True)
header = directory / "web_assets_gz.h"
contents = "".join(arrays)
if not header.exists() or header.read_text() != contents:
    header.write_text(contents)
env.AppendUnique(CPPPATH=[str(directory)])
