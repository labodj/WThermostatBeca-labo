import gzip
import hashlib
import http.server
import importlib.util
from pathlib import Path
import struct
import tempfile
import threading
import unittest
import urllib.request
from unittest.mock import patch


SPEC = importlib.util.spec_from_file_location("espupload", Path(__file__).resolve().parents[1] / "pio/espupload.py")
UPLOAD = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(UPLOAD)


def fixture_image():
    image = bytearray(8192)
    image[:4] = bytes([0xE9, 2, 3, 0x20])
    image[4096:4100] = bytes([0xE9, 5, 3, 0x20])
    image[4200:4213] = b"test firmware"
    # Reference CRC from the ESP8266 core's elf2bin.crc8266.
    struct.pack_into("<II", image, 4112, len(image), 0x1462B3E5)
    return bytes(image)


class UploadTests(unittest.TestCase):
    def test_preflight_and_uncertain_upload_are_never_retried(self):
        requests = []
        capacity = 4096
        outcome = "disconnect"

        class Device(http.server.BaseHTTPRequestHandler):
            def do_GET(self):
                requests.append("GET")
                self.send_response(200)
                self.end_headers()
                self.wfile.write(f"<p>Maximum OTA upload: <b id='capacity'>{capacity}</b>".encode())

            def do_POST(self):
                requests.append("POST")
                self.rfile.read(int(self.headers["Content-Length"]))
                if outcome == "disconnect":
                    return
                self.send_response(502 if outcome == "gateway" else 200)
                self.send_header("Content-Length", "400")
                self.end_headers()
                self.wfile.write(b"Update successful.")

            def log_message(self, *_):
                pass

        with tempfile.TemporaryDirectory() as temp, http.server.HTTPServer(("127.0.0.1", 0), Device) as server:
            worker = threading.Thread(target=server.serve_forever, daemon=True)
            worker.start()
            try:
                host = f"127.0.0.1:{server.server_port}"
                image = Path(temp) / "firmware.bin"
                image.write_bytes(fixture_image())
                for value in (0, -1, float("inf"), float("nan")):
                    with self.assertRaisesRegex(ValueError, "Timeout"):
                        UPLOAD.upload(host, image, timeout=value)
                self.assertEqual([], requests)
                with self.assertRaisesRegex(ValueError, "capacity"):
                    UPLOAD.upload(host, image)
                self.assertEqual(["GET"], requests)
                capacity = image.stat().st_size
                for outcome in ("disconnect", "truncated", "gateway"):
                    requests.clear()
                    with self.subTest(outcome=outcome), self.assertRaisesRegex(
                            UPLOAD.UploadUnconfirmed, "installed version"):
                        UPLOAD.upload(host, image, timeout=2)
                    self.assertEqual(["GET", "POST"], requests)
            finally:
                server.shutdown()
                worker.join(timeout=2)

    def test_validate_firmware_before_upload(self):
        raw = fixture_image()
        packed = gzip.compress(raw)
        for value in (raw, packed):
            UPLOAD.validate_firmware(value)
        oversized = bytes(0xFA001)
        for value in (oversized, gzip.compress(oversized)):
            with self.assertRaisesRegex(ValueError, "overwrite"):
                UPLOAD.validate_firmware(value)
        for offset in (2, 3, 4098, 4099):
            board = bytearray(raw)
            board[offset] = 0
            with self.assertRaisesRegex(ValueError, "DOUT"):
                UPLOAD.validate_firmware(board)
        for value in (b"", b"bad", raw[:-1], raw[:-1] + b"x", packed[:-1],
                      packed + b"\0", packed + gzip.compress(b""), gzip.compress(raw[:-1]),
                      gzip.compress(bytes((1 << 20) + 1)), packed[:-8] + bytes(8)):
            with self.subTest(length=len(value)), self.assertRaises(ValueError):
                UPLOAD.validate_firmware(value)

    def test_authenticated_upload_and_failed_update(self):
        received = []
        password = "test-pass"
        challenge = 'Digest realm="thermostat", nonce="test-nonce", qop="auth", algorithm=MD5'
        result = [200, b"<html>Update successful.</html>"]

        class Device(http.server.BaseHTTPRequestHandler):
            def do_GET(self):
                self.send_response(401)
                self.send_header("WWW-Authenticate", challenge)
                self.end_headers()

            def do_POST(self):
                self.server.testcase.assertEqual(self.headers["X-MD5"], hashlib.md5(fixture_image()).hexdigest())
                auth = self.headers.get("Authorization", "")
                self.server.testcase.assertTrue(auth.startswith("Digest "))
                fields = urllib.request.parse_keqv_list(urllib.request.parse_http_list(auth[7:]))
                digest = lambda text: hashlib.md5(text.encode()).hexdigest()
                expected = digest(":".join([digest(f"admin:thermostat:{password}"), "test-nonce", fields["nc"], fields["cnonce"], "auth", digest("POST:/firmware")]))
                if expected != fields["response"]:
                    self.send_response(401)
                    self.end_headers()
                    return
                received.append(self.rfile.read(int(self.headers["Content-Length"])))
                self.send_response(result[0])
                self.end_headers()
                self.wfile.write(result[1])

            def log_message(self, *_):
                pass

        server = http.server.HTTPServer(("127.0.0.1", 0), Device)
        server.testcase = self
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            with tempfile.TemporaryDirectory() as temp:
                image = Path(temp) / "firmware.bin"
                image.write_bytes(fixture_image())
                host = f"127.0.0.1:{server.server_port}"
                self.assertTrue(UPLOAD.upload(host, image, password="test-pass"))
                self.assertIn(b"test firmware", received[0])
                result[:] = [200, b"Update failed"]
                with self.assertRaisesRegex(ValueError, "did not confirm"):
                    UPLOAD.upload(host, image, password="test-pass")
                result[:] = [400, b"invalid image"]
                with self.assertRaises(UPLOAD.urllib.error.HTTPError) as failed:
                    UPLOAD.upload(host, image, password="test-pass")
                failed.exception.close()
                with self.assertRaises(UPLOAD.urllib.error.HTTPError) as failed:
                    UPLOAD.upload(host, image, password="wrong-password")
                failed.exception.close()
                result[:] = [200, b"Update successful."]
                challenge += ", charset=UTF-8"
                password = "caffè-温度🌡"
                self.assertTrue(UPLOAD.upload(host, image, password=password))
                self.assertIn(b"test firmware", received[-1])
        finally:
            server.shutdown()
            server.server_close()
            worker.join(timeout=2)

    def test_input_and_failure_exit_status(self):
        for host in ["http://user:password@localhost", "http://localhost/other", "file:///tmp/image", "http://localhost/?x"]:
            with self.assertRaises(ValueError):
                UPLOAD.upload(host, "does-not-exist")
        # Reject the image before opening a network connection or reading the whole file.
        with patch.object(Path, "open") as opened, patch.object(urllib.request, "build_opener") as opener:
            stream = opened.return_value.__enter__.return_value
            stream.read.return_value = bytes((1 << 20) + 1)
            with self.assertRaisesRegex(ValueError, "1 MiB"):
                UPLOAD.upload("localhost", "large-image.bin")
            stream.read.assert_called_once_with((1 << 20) + 1)
            opener.assert_not_called()
        with patch.object(UPLOAD, "upload", side_effect=ValueError("invalid image")):
            self.assertEqual(1, UPLOAD.main(["-u", "localhost", "-f", "image.bin"]))
        with patch.object(UPLOAD, "upload", side_effect=UPLOAD.UploadUnconfirmed()):
            self.assertEqual(2, UPLOAD.main(["-u", "localhost", "-f", "image.bin"]))
        with patch.object(UPLOAD, "upload", return_value=True):
            self.assertEqual(0, UPLOAD.main(["-u", "localhost", "-f", "image.bin"]))
