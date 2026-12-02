"""Pack the browser assets into flash at build time (no runtime compression)."""
import json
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
assets["HOME_JS"] = "home.js"
arrays = []
for name, filename in assets.items():
    files = {"HOME_JS": ["dial.js", "home.js"], "PAGE_JS": ["common.js", "admin.js"]}.get(name, [filename])
    source = b"\n".join((root / "ui" / file).read_bytes() for file in files)
    if name == "SCHEDULE_JS":
        # These controls only exist with JS. Deliver their CSS with the editor.
        css = (root / "ui/editor.css").read_text()
        source += ("\ndocument.head.appendChild(document.createElement('style')).textContent=" + json.dumps(css) + ";").encode()
    if optimize_js and filename.endswith(".js"):
        source = run([node, str(terser), "--compress", "passes=2", "--mangle"],
                     input=source, stdout=-1, check=True).stdout
    data = compress(source)
    arrays.append(f"static const uint8_t {name}_GZ[] PROGMEM = {{{','.join(map(str, data))}}};\n")
directory = Path(env.subst("$BUILD_DIR")) / "generated"
directory.mkdir(parents=True, exist_ok=True)
header = directory / "web_assets_gz.h"
contents = "".join(arrays)
if not header.exists() or header.read_text() != contents:
    header.write_text(contents)
env.AppendUnique(CPPPATH=[str(directory)])
