import contextlib
import gzip
import json
import io
import shutil
import subprocess
import sys
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch


ROOT = Path(__file__).resolve().parents[1]


class BuildToolsTests(unittest.TestCase):
    def test_web_scratch_buffer_preserves_the_pinned_dependency(self):
        import fnmatch
        import runpy

        env = Mock()
        runpy.run_path(str(ROOT / "pio/web_buffer.py"), init_globals={"env": env, "Import": Mock()})
        transform, pattern = env.AddBuildMiddleware.call_args.args
        source = ROOT / ".pio/libdeps/wthermostat/ESPAsyncWebServer/src/WebAuthentication.cpp"
        self.assertTrue(fnmatch.fnmatch(str(source), pattern))
        self.assertFalse(fnmatch.fnmatch(str(source.with_name("WebRequest.cpp")), pattern))
        original = source.read_bytes()
        with tempfile.TemporaryDirectory() as folder:
            env.subst.return_value = folder
            env.File.side_effect = Path
            node = Mock()
            node.srcnode().get_abspath.return_value = str(source)
            dest = transform(env, node)
            self.assertTrue(dest.is_relative_to(folder))
            self.assertEqual(source.read_bytes(), original)
            contents = dest.read_text()
            self.assertIn("alignas(uint32_t) uint8_t _buf[16] = {};", contents)
            self.assertNotIn("malloc(16)", contents)
            self.assertNotIn("free(_buf)", contents)
            # A different dependency must trigger review before applying any edits.
            node.srcnode().get_abspath.return_value = str(dest)
            with self.assertRaisesRegex(ValueError, "ESPAsyncWebServer changed"):
                transform(env, node)

    def test_compiler_guard_in_real_symbol_table(self):
        """A second TU can use the same local name without sharing storage."""
        from native_support import compiler
        with patch.object(sys, "path", [str(ROOT / "pio"), *sys.path]):
            from firmware_budget import check_linked_image

        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            # Link an ELF with the address of the original failure. Never run
            # it. The compiler emits the guard and chooses the mangled names.
            (path / "panel.cpp").write_text(r"""
static volatile int n;
static int table() {
    static const int entities __attribute__((section(".espflash"), used)) = INIT;
    return entities;
}
int main() { return table(); }
""")
            (path / "other.cpp").write_text(r"""
static volatile int n;
static int table() {
    static const int entities = n + 1;
    return entities;
}
int readOther() { return table(); }
""")
            elf = path / "test.elf"
            for init in ("n + 1", "1"):
                with self.subTest(initializer=init):
                    subprocess.run([*compiler(), "-std=c++17", "-O0", "-no-pie", "-DINIT=" + init,
                                    "-Wl,--section-start=.espflash=0x40266f6c",
                                    "panel.cpp", "other.cpp", "-o", str(elf)], check=True, cwd=path)
                    if init == "1":
                        check_linked_image(elf)
                    else:
                        with self.assertRaisesRegex(ValueError, "Dynamic initializer.*entities"):
                            check_linked_image(elf)

    def test_dynamic_flash_table_rejected_before_publication(self):
        with patch.object(sys, "path", [str(ROOT / "pio"), *sys.path]):
            from firmware_budget import check_initializers
        entity = "ZN11WBecaDevice24sendMqttHassAutodiscoverEbE8entities"
        guard = "_ZGV" + entity
        for address in (0x40200000, 0x40266F6C, 0x402FFFFF):
            with self.subTest(address=address):
                with self.assertRaisesRegex(ValueError, "Dynamic initializer.*entities"):
                    check_initializers({guard: 0x3FFF0470, "_Z" + entity: address})
        check_initializers({guard: 0x3FFF0470, "_Z" + entity: 0x3FFF0400})
        check_initializers({"_Z" + entity: 0x40266F6C})
        with self.assertRaisesRegex(ValueError, "Dynamic initializer.*table"):
            check_initializers({"_ZGV5table": 0x3FFF0470, "table": 0x40266F6C})

    def test_next_ota_is_limited_by_the_installed_sector_boundary(self):
        with patch.object(sys, "path", [str(ROOT / "pio"), *sys.path]):
            from firmware_budget import next_ota
        for size, limit in [(499712, 524288), (499713, 520192), (503456, 520192),
                            (503808, 520192), (503809, 516096), (507904, 516096), (507905, 512000)]:
            with self.subTest(size=size):
                self.assertEqual(limit, next_ota(size))

    def test_packed_scripts_match_both_firmware_profiles(self):
        import re

        with tempfile.TemporaryDirectory() as tmp:
            class Environment:
                def subst(self, name):
                    return {"$PROJECT_DIR": str(ROOT), "$BUILD_DIR": tmp}[name]

                def AppendUnique(self, **kwargs):
                    pass

            def pack():
                script = ROOT / "pio/web_assets.py"
                with patch.object(sys, "path", [str(script.parent), *sys.path]):
                    exec(compile(script.read_text(), str(script), "exec"), {"Import": lambda *_: None, "env": Environment()})
                header = (Path(tmp) / "generated/web_assets_gz.h").read_text()
                return [(name, gzip.decompress(bytes(map(int, data.split(",")))).decode())
                        for name, data in re.findall(r"(\w+)_GZ\[\] PROGMEM = \{([\d,]+)\}", header)]

            def source(name):
                return (ROOT / "ui" / name).read_text()

            editor = source("schedules.js") + "\ndocument.head.appendChild(document.createElement('style')).textContent=" + json.dumps(source("editor.css")) + ";"
            home = source("dial.js") + "\n" + source("home.js") + "\ndocument.head.appendChild(document.createElement('style')).textContent=" + json.dumps(source("home.css")) + ";"
            scripts = [("PAGE_CSS", source("style.css")), ("PAGE_JS", source("common.js") + "\n" + source("admin.js")),
                       ("SCHEDULE_JS", editor), ("WEBLOG_JS", source("weblog.js")),
                       ("HOME_JS", home)]
            with patch("shutil.which", return_value=None), contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(scripts, pack())
            if not shutil.which("node") or not (ROOT / "ui/node_modules/terser/bin/terser").is_file():
                self.skipTest("Install Node.js and the locked UI build dependencies")
            packed = pack()
            self.assertEqual([name for name, _ in scripts], [name for name, _ in packed])
            self.assertEqual(packed[0], scripts[0])  # CSS is passed through unchanged.
            for (_, original), (_, optimized) in zip(scripts[1:], packed[1:], strict=True):
                self.assertLess(len(gzip.compress(optimized.encode())), len(gzip.compress(original.encode())))
                subprocess.run(["node", "--check"], input=optimized, text=True, check=True)
            shared = dict(packed)["PAGE_JS"]
            for handler in ("sp", "hideStaticIpGroup", "hideMqttGroup", "disableBtn"):
                self.assertIn(f"function {handler}(", shared)

    def test_serial_decoder_recovers_after_incomplete_lines(self):
        from arduino.espminiterm import ESPStackDecoder

        decoder = ESPStackDecoder()
        for _ in range(32):
            chunk = "x" * 1024
            self.assertEqual(chunk, decoder.rx(chunk))
            self.assertLessEqual(len(decoder.rxbuf), 4096)
        self.assertEqual("\nException ():\n", decoder.rx("\nException ():\n"))
        self.assertEqual("Exception (", decoder.rx("Exception ("))
        self.assertIn("LoadProhibitedCause", decoder.rx("28):\r\n"))
        self.assertEqual("", decoder.rxbuf)

    def test_firmware_artifact_names_and_debug_symbols(self):
        class Environment:
            def GetProjectConfig(self):
                return self

            def get(self, section, name):
                self_outer.assertEqual(("common", "appversion"), (section, name))
                return "custom-build"

            def subst(self, value):
                self_outer.assertEqual("$PIOENV", value)
                return "wthermostat"

            def AddPostAction(self, *_):
                pass

        self_outer = self
        namespace = {"env": Environment(), "projenv": Environment(), "Import": lambda *_: None}
        namespace["env"].NoCache = Mock()
        with contextlib.chdir(ROOT), contextlib.redirect_stdout(io.StringIO()), patch.object(sys, "path", [str(ROOT / "pio"), *sys.path]):
            exec(compile((ROOT / "pio/name-firmware.py").read_text(), "name-firmware.py", "exec"), namespace)
        namespace["env"].NoCache.assert_called_once_with(["$BUILD_DIR/${PROGNAME}.elf", "$BUILD_DIR/${PROGNAME}.bin"])
        with tempfile.TemporaryDirectory() as temp, contextlib.chdir(temp), contextlib.redirect_stdout(io.StringIO()):
            build = Path(temp) / ".pioenvs/wthermostat"
            build.mkdir(parents=True)
            (build / "firmware.bin").write_bytes(b"binary")
            (build / "firmware.elf").write_bytes(b"symbols")
            (build / "firmware.map").write_text("map")
            namespace["check_linked_image"] = check_linked_image = Mock()
            namespace["bin_map_copy"]([], [build / "firmware.bin"], namespace["env"])
            check_linked_image.assert_called_once_with(build / "firmware.elf")
            name = "wthermostat-custom-build"
            self.assertEqual(b"binary", Path("build_output/firmware", name + ".bin").read_bytes())
            self.assertEqual(b"binary", gzip.decompress(Path("build_output/firmware", name + ".bin.gz").read_bytes()))
            self.assertEqual(b"symbols", Path("build_output/map", name + ".elf").read_bytes())
            self.assertEqual("map", Path("build_output/map", name + ".map").read_text())

            # A disk or compressor failure must not replace the only known
            # working image or leave symbols belonging to a different BIN.
            files = [p for p in Path("build_output").rglob("*") if p.is_file()]
            previous = {p: p.read_bytes() for p in files}
            (build / "firmware.bin").write_bytes(b"second")
            (build / "firmware.elf").write_bytes(b"second-symbols")
            (build / "firmware.map").write_text("second-map")
            with patch.dict(namespace, check_linked_image=Mock(side_effect=ValueError("flash initializer"))):
                with self.assertRaisesRegex(ValueError, "flash initializer"):
                    namespace["bin_map_copy"]([], [build / "firmware.bin"], namespace["env"])
            self.assertEqual(previous, {p: p.read_bytes() for p in Path("build_output").rglob("*") if p.is_file()})
            with patch.dict(namespace, compress=Mock(side_effect=OSError("disk full"))):
                with self.assertRaises(OSError):
                    namespace["bin_map_copy"]([], [build / "firmware.bin"], namespace["env"])
            self.assertEqual(previous, {p: p.read_bytes() for p in Path("build_output").rglob("*") if p.is_file()})

    def test_release_gzip_reuses_a_single_matching_member(self):
        with patch.object(sys, "path", [str(ROOT / "pio"), *sys.path]):
            from firmware_gzip import read_firmware_gzip
        image = b"firmware"
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "firmware.bin.gz"
            self.assertEqual(image, gzip.decompress(read_firmware_gzip(path, image)))
            packed = gzip.compress(image, mtime=123)
            path.write_bytes(packed)
            self.assertEqual(packed, read_firmware_gzip(path, image))
            for damaged in (packed[:-1], packed + gzip.compress(b""), packed + b"\0",
                            gzip.compress(b"stale"), b"broken"):
                with self.subTest(damaged=damaged):
                    path.write_bytes(damaged)
                    with self.assertRaises(ValueError):
                        read_firmware_gzip(path, image)

    def test_optimized_packaging_rejects_dirty_sources_and_damaged_images(self):
        with tempfile.TemporaryDirectory() as temp:
            caller = Path(temp)
            project = caller / "project"
            subprocess.run(["git", "init", "-q", str(project)], check=True)
            (project / ".git/info/exclude").write_text("/pio/\n/platformio.ini\n/build_output/\n")
            script = project / "pio/package.py"
            script.parent.mkdir()
            shutil.copyfile(ROOT / "pio/package.py", script)
            shutil.copyfile(ROOT / "pio/firmware_gzip.py", script.with_name("firmware_gzip.py"))
            shutil.copyfile(ROOT / "platformio.ini", project / "platformio.ini")
            images = project / "build_output/firmware"
            images.mkdir(parents=True)
            data = bytearray(4200)
            data[:4] = bytes([0xe9, 2, 3, 0x20])
            data[4096:4100] = bytes([0xe9, 5, 3, 0x20])
            data[48:53] = b"\0dev\0"
            (images / "wthermostat-dev.bin").write_bytes(data)
            dirty = project / "unfinished.cpp"
            dirty.touch()
            command = [sys.executable, "-O", str(script), "dev", "--output", "release"]
            for message in ("Commit sources before packaging", "Arduino CRC/size mismatch"):
                result = subprocess.run(command, cwd=caller, capture_output=True, text=True)
                self.assertNotEqual(0, result.returncode)
                self.assertIn(message, result.stderr)
                self.assertFalse((caller / "release").exists())
                self.assertEqual([], list(caller.glob(".wthermostat-*")))
                dirty.unlink(missing_ok=True)

    def test_ci_tag_version_matches_local_firmware_version(self):
        import os
        import subprocess
        import textwrap
        text = (ROOT / '.github/workflows/build.yml').read_text()
        start = text.index('          version="${GITHUB_REF_NAME')
        end = text.index('      - name: Build all firmware variants', start)
        script = 'git(){ printf abc1234; }; date(){ printf 20261027; };\n' + textwrap.dedent(text[start:end])
        for ref, name, expected in [
            ('refs/tags/v1.25.0-labo.1', 'v1.25.0-labo.1', '1.25.0-labo.1'),
            ('refs/heads/feature/wifi', 'feature/wifi', 'feature_wifi-20261027-abc1234'),
        ]:
            with self.subTest(ref=ref), tempfile.TemporaryDirectory() as directory:
                path = Path(directory)
                env = dict(os.environ, GITHUB_REF=ref, GITHUB_REF_NAME=name,
                           GITHUB_ENV=str(path / 'env'), GITHUB_OUTPUT=str(path / 'output'))
                subprocess.run(['bash', '-eu', '-c', script], cwd=path, env=env, check=True)
                self.assertEqual(f'version={expected}\n', (path / 'output').read_text())
                self.assertEqual(f'[common]\nappversion = {expected}\n',
                                 (path / 'platformio_override.ini').read_text())
