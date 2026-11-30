import hashlib
import io
import json
import os
import subprocess
import sys
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.request import parse_http_list, parse_keqv_list
from pathlib import Path
from unittest.mock import patch

from arduino import capture_uart
from arduino.decode_uart import decode_capture


def frame(command, payload, version=1):
    body = b"\x55\xaa" + bytes((version, command)) + len(payload).to_bytes(2, "big") + payload
    return body + bytes((sum(body) & 0xff,))


class UartCaptureTests(unittest.TestCase):
    def test_all_units_and_unknown_commands_are_preserved(self):
        payload = bytes.fromhex("68 01 00 01 01 f0 fe 01 00") + bytes(range(256))
        a, b = decode_capture(frame(7, payload) + frame(0xe1, b"\x55\xaa", version=9))
        self.assertEqual(a["units"], [
            {"id": 104, "type": 1, "value": "01"},
            {"id": 240, "type": 254, "value": bytes(range(256)).hex()},
        ])
        self.assertEqual((b["version"], b["command"], b["payload"]), (9, 225, "55aa"))

    def test_recovery_after_noise_truncation_and_bad_checksum(self):
        query = bytes.fromhex("55 aa 00 08 00 00 07")
        data = b"\xff" + query[:-1] + b"\x00" + bytes.fromhex("55 aa 00 01 ff ff") + query + b"\x55\xaa"
        records = list(decode_capture(data))
        self.assertEqual([(r["offset"], r["event"]) for r in records if r["event"] != "unframed"],
                         [(1, "bad_checksum"), (8, "incomplete_candidate"), (14, "frame"), (21, "short_header")])

    def test_invalid_units_retain_original_payload_and_offset(self):
        unit = bytes.fromhex("01 01 00 01 00")
        for suffix in (b"\x02", bytes.fromhex("02 02 00 04 00")):
            record, = decode_capture(frame(7, unit + suffix))
            self.assertEqual(record["invalid_units_at"], len(unit))
            self.assertEqual(record["payload"], (unit + suffix).hex())
        empty, = decode_capture(frame(6, b""))
        self.assertEqual(empty["invalid_units_at"], 0)

    def test_cli_keeps_direction_and_per_file_offsets(self):
        tool = Path(__file__).resolve().parents[1] / "arduino/decode_uart.py"
        with tempfile.TemporaryDirectory() as directory:
            rx, tx = (Path(directory) / name for name in ("rx.bin", "tx.bin"))
            rx.write_bytes(frame(7, bytes.fromhex("68 01 00 01 01")))
            tx.write_bytes(bytes.fromhex("55 aa 00 08 00 00 07"))
            command = [sys.executable, str(tool), "--from-esp", str(tx), "--from-mcu", str(rx)]
            records = [json.loads(line) for line in subprocess.check_output(command).splitlines()]
            self.assertEqual([(r["sender"], r["command"], r["offset"]) for r in records],
                             [("MCU", 7, 0), ("ESP", 8, 0)])
            rx.write_bytes(b"")
            self.assertEqual(len(subprocess.check_output(command).splitlines()), 1)


class UartCollectorTests(unittest.TestCase):
    @staticmethod
    def page(boot, rx, tx):
        fields = {"boot ID": boot, "RX overruns": 2, "RX errors": 1}
        for name, data, capacity in (("RX", rx, 1024), ("TX", tx, 512)):
            fields[name + " count"] = len(data)
            fields[name + " bytes"] = data[-capacity:].hex()
        return "".join(f"<tr><th scope='row'>UART {k}:</th><td>{v}</td></tr>"
                       for k, v in fields.items()).encode()

    def test_transport_gaps_overlaps_and_large_counts(self):
        count = (1 << 32) + 8
        self.assertEqual(capture_uart.delta((count, b"abc"), count + 1, b"bcd"), (count, b"d", ""))
        self.assertEqual(capture_uart.delta((8, b"abc"), 12, b"def"), (9, b"def", "gap"))
        self.assertEqual(capture_uart.delta((8, b"abc"), 9, b"bad"), (6, b"bad", "overlap_mismatch"))
        self.assertEqual(capture_uart.delta((8, b"abc"), 2, b"de"), (0, b"de", "counter_reset"))

    def test_http_collection_is_contiguous_across_failures_and_splits_after_reboot(self):
        stopped = threading.Event()
        replies = [self.page(11, b"abc", b"x"), OSError("Wi-Fi offline"), self.page(11, b"abcd", b"xy"),
                   b"x" * (capture_uart.MAX_PAGE + 1), self.page(12, b"a", b""), None]

        def fetch(url, timeout):
            reply = replies.pop(0)
            if reply is None:
                stopped.set()
                raise OSError("end of test")
            if isinstance(reply, Exception):
                raise reply
            return io.BytesIO(reply)

        with tempfile.TemporaryDirectory() as folder, patch.object(capture_uart, "urlopen", fetch):
            dest = Path(folder) / "trace"
            self.assertEqual(capture_uart.collect("http://example.test/info", dest, 5, .001, stopped), 7)
            segments = [p.read_bytes() for p in sorted(dest.glob("*.bin"))]
            self.assertEqual(segments, [b"abcd", b"xy", b"a", b""])
            records = [json.loads(line) for line in (dest / "events.jsonl").read_text().splitlines()]
            self.assertEqual([r["boot"] for r in records if "boot" in r], [11, 12])
            self.assertEqual([r["error"] for r in records if "error" in r], ["OSError", "ValueError", "OSError"])
            self.assertEqual([r["errors"] for r in records if "errors" in r], [[2, 1]] * 3)
            self.assertEqual(records[-1]["saved_bytes"], 7)

    def test_digest_capture_rejection_and_redirect(self):
        page = self.page(1, b"abc", b"")
        counts, challenges, destination = [], [], []
        nonce = "capture-test"
        password = "pässword-test"

        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):
                valid = False
                if self.server is other:
                    destination.append(self.path)
                    self.send_response(200)
                else:
                    auth = self.headers.get("Authorization", "")
                    fields = parse_keqv_list(parse_http_list(auth[7:])) if auth.startswith("Digest ") else {}
                    def md5(text):
                        return hashlib.md5(text.encode(), usedforsecurity=False).hexdigest()
                    nc = fields.get("nc")
                    valid = (fields.get("username") == "admin" and fields.get("nonce") == nonce and
                             fields.get("uri") == self.path and fields.get("response") == md5(":".join([
                                 md5("admin:panel:" + password), nonce, nc, fields["cnonce"], "auth", md5("GET:" + self.path)])))
                    if not valid:
                        self.send_response(401)
                        challenges.append(self.path)
                        self.send_header("WWW-Authenticate", f'Digest realm="panel", qop="auth", algorithm=MD5, charset=UTF-8, nonce="{nonce}"')
                    elif self.path == "/redirect":
                        self.send_response(302)
                        self.send_header("Location", f"http://127.0.0.1:{other.server_port}/elsewhere")
                    elif self.path == "/denied":
                        self.send_response(403)
                    else:
                        counts.append(nc)
                        self.send_response(200)
                self.end_headers()
                if self.path == "/info" and valid:
                    self.wfile.write(page)

            def log_message(self, *_):
                pass

        with HTTPServer(("127.0.0.1", 0), Handler) as other, HTTPServer(("127.0.0.1", 0), Handler) as panel:
            workers = []
            for server in (other, panel):
                thread = threading.Thread(target=server.serve_forever, kwargs={"poll_interval": .01}, daemon=True)
                thread.start()
                workers.append((server, thread))
            try:
                with tempfile.TemporaryDirectory() as directory, patch("signal.signal"), patch.dict(os.environ):
                    def capture(route, password_value, duration="2"):
                        os.environ["WTHERMOSTAT_PASSWORD"] = password_value
                        dest = Path(directory) / (route + "-" + str(len(challenges)))
                        args = [f"http://127.0.0.1:{panel.server_port}/{route}", str(dest),
                                "--username", "admin", "--seconds", duration, "--interval", ".01"]
                        capture_uart.main(args)
                        return dest

                    self.assertTrue(capture("info", password, ".3").is_dir())
                    self.assertGreater(len(counts), 1)
                    self.assertEqual(challenges, ["/info"])
                    self.assertEqual([int(n, 16) for n in counts], list(range(1, len(counts) + 1)))
                    for route, pwd, status in (("info", "wrong", 401), ("redirect", password, 302), ("denied", password, 403)):
                        with self.subTest(route=route), patch("sys.stderr", new_callable=io.StringIO) as errors:
                            before = len(challenges)
                            with self.assertRaises(SystemExit) as failed:
                                capture(route, pwd)
                            self.assertEqual(1, failed.exception.code)
                            self.assertIn(f"HTTP {status}", errors.getvalue())
                            self.assertEqual(2 if status == 401 else 1, len(challenges) - before)
                    self.assertEqual([], destination)
            finally:
                for server, thread in workers:
                    server.shutdown()
                    thread.join(timeout=2)

    def test_reject_invalid_page_interval_and_empty_capture(self):
        html = self.page(1, b"", b"")
        for invalid in (b"", html.replace(b"boot ID", b"bad"), html.replace(b"RX count:</th><td>0", b"RX count:</th><td>1")):
            with self.assertRaises(ValueError):
                capture_uart.parse_info(invalid)
        with tempfile.TemporaryDirectory() as folder, patch("sys.stderr", new_callable=io.StringIO), patch("signal.signal"):
            for args, status in [(["file:///tmp/info", folder], 2),
                                 (["http://example:dummy@example.test/info", folder], 2),
                                 (["http://example.test/info", folder, "--interval", "nan"], 2),
                                 (["http://example.test/info", folder + "/empty", "--seconds", ".01"], 1)]:
                with patch.object(capture_uart, "urlopen", side_effect=lambda *a, **kw: io.BytesIO(html)):
                    with self.assertRaises(SystemExit) as failure:
                        capture_uart.main(args)
                self.assertEqual(failure.exception.code, status)
