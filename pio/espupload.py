#!/usr/bin/env python3
"""Upload an ESP8266 image; credentials stay out of command lines and logs."""
import argparse
import getpass
import hashlib
import http.client
import math
import os
from pathlib import Path
import re
import secrets
import struct
import sys
import urllib.error
import urllib.parse
import urllib.request
import zlib


MAX_IMAGE_BYTES = 1 << 20
SETTINGS_START = 0xFA000  # pio/wthermostat.flash.1m.ld


class UploadUnconfirmed(ValueError):
    """The device may have rebooted before the HTTP response arrived."""

    def __init__(self):
        super().__init__("Device did not confirm the update. Check the installed version before retrying.")


def validate_firmware(image):
    """Reject damaged input before opening a connection to the thermostat."""
    if not image or len(image) > MAX_IMAGE_BYTES:
        raise ValueError("Firmware must be non-empty and no larger than 1 MiB")
    if image.startswith(b"\x1f\x8b"):
        # eboot inflates one member and reads the size from the last four bytes.
        stream = zlib.decompressobj(wbits=31)
        try:
            image = stream.decompress(image, MAX_IMAGE_BYTES + 1)
        except zlib.error as exc:
            raise ValueError("Invalid firmware gzip") from exc
        if not stream.eof or stream.unused_data or len(image) > MAX_IMAGE_BYTES:
            raise ValueError("Expected one complete firmware gzip member within 1 MiB")

    if len(image) > SETTINGS_START:
        raise ValueError("Firmware would overwrite thermostat settings")
    if len(image) < 4120 or image[0] != 0xE9 or image[4096] != 0xE9:
        raise ValueError("Missing ESP8266 bootloader or application header")
    if any(image[offset + 2] != 3 or image[offset + 3] >> 4 != 2 for offset in (0, 4096)):
        raise ValueError("Expected a 1 MiB DOUT thermostat image")
    size, stored_crc = struct.unpack_from("<II", image, 4112)
    if size != len(image):
        raise ValueError("ESP8266 firmware size mismatch")
    # Arduino elf2bin.py zeros these fields and processes MSB first. Mirror the
    # bits for zlib's reflected CRC32, then undo its final XOR and reflection.
    mirror = bytes(int(f"{byte:08b}"[::-1], 2) for byte in range(256))
    data = image[:4112] + bytes(8) + image[4120:]
    crc = zlib.crc32(data.translate(mirror)) ^ 0xFFFFFFFF
    if int(f"{crc:032b}"[::-1], 2) != stored_crc:
        raise ValueError("ESP8266 firmware CRC mismatch")


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


class Utf8DigestAuthHandler(urllib.request.HTTPDigestAuthHandler):
    def get_algorithm_impls(self, algorithm):
        if algorithm != "MD5":
            return super().get_algorithm_impls(algorithm)

        # urllib hashes ASCII credentials even when the device advertises UTF-8.
        def digest(text):
            return hashlib.md5(text.encode("utf-8")).hexdigest()

        return digest, lambda secret, data: digest(f"{secret}:{data}")


def upload(host, filename, username="admin", password=None, timeout=30):
    if not math.isfinite(timeout) or timeout <= 0:
        raise ValueError("Timeout must be finite and positive")
    base = urllib.parse.urlsplit(host if "://" in host else "http://" + host)
    if (base.scheme not in ("http", "https") or not base.hostname or base.username
            or base.password or base.path not in ("", "/") or base.query or base.fragment):
        raise ValueError("Specify a device IP/hostname, optionally with http(s) and a port")
    url = urllib.parse.urlunsplit((base.scheme, base.netloc, "/firmware", "", ""))
    with Path(filename).open("rb") as stream:
        image = stream.read(MAX_IMAGE_BYTES + 1)
    validate_firmware(image)
    boundary = "WThermostat" + secrets.token_hex(16)
    data = (f'--{boundary}\r\nContent-Disposition: form-data; name="file"; '
            'filename="firmware.bin"\r\nContent-Type: application/octet-stream\r\n\r\n').encode()
    data = b"".join((data, image, f"\r\n--{boundary}--\r\n".encode()))
    request = urllib.request.Request(url, data=data, headers={
        "Content-Type": "multipart/form-data; boundary=" + boundary,
        # Transfer integrity only. Verify release provenance separately.
        "X-MD5": hashlib.md5(image, usedforsecurity=False).hexdigest(),
    })
    opener = urllib.request.build_opener(NoRedirect())
    # Obtain the Digest challenge with GET, before sending any firmware bytes.
    try:
        with opener.open(url, timeout=timeout) as response:
            # Older pages and Digest challenges may omit this hint. The device
            # still enforces the limit. Gzip uses the size on the wire here.
            capacity = re.search(rb"""<b id=['"]capacity['"]>([0-9]+)</b>""", response.read(65536))
            if capacity and len(image) > int(capacity[1]):
                raise ValueError("Firmware exceeds this device's OTA capacity")
    except urllib.error.HTTPError as error:
        challenge = error.headers.get("WWW-Authenticate", "")
        error.close()
        if error.code != 401 or not challenge.lower().startswith("digest "):
            raise
        if password is None:
            password = os.environ.get("WTHERMOSTAT_PASSWORD")
        if password is None:
            password = getpass.getpass(f"WiFi password for {username}@{base.netloc}: ")
        manager = urllib.request.HTTPPasswordMgr()
        fields = urllib.request.parse_keqv_list(urllib.request.parse_http_list(challenge[7:]))
        manager.add_password(fields.get("realm"), url, username, password)
        handler_type = (Utf8DigestAuthHandler if fields.get("charset", "").lower() == "utf-8"
                        else urllib.request.HTTPDigestAuthHandler)
        handler = handler_type(manager)
        authorization = handler.get_authorization(request, fields)
        if not authorization:
            raise ValueError("Device did not offer a supported Digest authentication challenge") from error
        request.add_header("Authorization", "Digest " + authorization)
    try:
        with opener.open(request, timeout=timeout) as response:
            body = response.read(65537)
            if (response.status != 200 or response.length or len(body) > 65536
                    or b"Update successful." not in body):
                raise UploadUnconfirmed()
    except urllib.error.HTTPError as error:
        if error.code < 500:
            raise
        error.close()
        raise UploadUnconfirmed() from error
    except (OSError, http.client.HTTPException) as error:
        raise UploadUnconfirmed() from error
    return True


def parser(argv=None):
    options = argparse.ArgumentParser(description=__doc__)
    options.add_argument("-u", "--host", required=True)
    options.add_argument("-f", "--file", dest="image", required=True)
    options.add_argument("--username", default="admin")
    options.add_argument("--timeout", type=float, default=30)
    options.add_argument("-d", "--debug", action="store_true", help="Print the file name")
    return options.parse_args(argv)


def main(argv=None):
    options = parser(argv)
    try:
        if options.debug:
            print(f"Uploading {Path(options.image).name}")
        upload(options.host, options.image, username=options.username, timeout=options.timeout)
    except UploadUnconfirmed as error:
        print(f"Upload outcome unknown. {error}", file=sys.stderr)
        return 2
    except (OSError, ValueError, http.client.HTTPException) as error:
        print(f"Upload failed: {error}", file=sys.stderr)
        return 1
    print("Update successful.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
