"""Collect MCU-to-ESP (RX) and ESP-to-MCU (TX) bytes from a panel-capture firmware's /info page."""

import argparse
import getpass
import hashlib
import json
import math
import os
import re
import signal
import sys
import time
import threading
from http.client import HTTPException
from pathlib import Path
from urllib.error import HTTPError
from urllib.parse import urlsplit
from urllib.request import HTTPDigestAuthHandler, HTTPPasswordMgrWithDefaultRealm, HTTPRedirectHandler, build_opener, urlopen


MAX_PAGE = 32 * 1024
ROW = re.compile(rb"<th scope='row'>UART ([^<:]+):</th><td>([0-9a-fA-F]*)</td>")


def parse_info(html):
    rows = ROW.findall(html)
    fields = dict(rows)
    if len(rows) != len(fields):
        raise ValueError("duplicate UART row")

    def number(key):
        raw = fields.get(key, b"")
        if not raw.isdigit() or len(raw) > 20 or int(raw) >= 1 << 64:
            raise ValueError(f"invalid UART {key.decode()} value")
        return int(raw)

    boot = number(b"boot ID")
    windows = {}
    for name, capacity in (("RX", 1024), ("TX", 512)):
        count = number(name.encode() + b" count")
        raw = fields.get(name.encode() + b" bytes")
        if raw is None or len(raw) != 2 * min(count, capacity):
            raise ValueError(f"{name} window size inconsistent with count")
        windows[name] = (count, bytes.fromhex(raw.decode("ascii")))
    return boot, windows, [number(b"RX overruns"), number(b"RX errors")]


def delta(previous, count, window):
    start = count - len(window)
    if previous is None:
        return start, window, "initial" if start else "start"
    prev_count, prev_window = previous
    if count < prev_count:
        return start, window, "counter_reset"
    if start > prev_count:
        return start, window, "gap"
    left = max(start, prev_count - len(prev_window))
    overlap = prev_count - left
    if overlap and prev_window[-overlap:] != window[left - start:prev_count - start]:
        return start, window, "overlap_mismatch"
    return prev_count, window[prev_count - start:], ""


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


class PanelDigest(HTTPDigestAuthHandler):
    challenge = None

    def get_algorithm_impls(self, algorithm):
        # The thermostat advertises MD5 and UTF-8. urllib assumes ASCII.
        if algorithm.upper() == "MD5":
            def digest(value):
                return hashlib.md5(value.encode("utf-8"), usedforsecurity=False).hexdigest()
            return digest, lambda secret, data: digest(f"{secret}:{data}")
        return super().get_algorithm_impls(algorithm)

    def get_authorization(self, req, challenge):
        header = super().get_authorization(req, challenge)
        if header:
            self.challenge = challenge
        return header

    def http_request(self, req):
        # Reuse the nonce between polls. The device has four challenge slots.
        if self.challenge and not req.has_header("Authorization"):
            header = self.get_authorization(req, self.challenge)
            req.add_unredirected_header("Authorization", "Digest " + header)
        return req

    https_request = http_request

    def http_error_401(self, req, fp, code, msg, headers):
        if getattr(req, "_digest_retried", False) or not headers.get("WWW-Authenticate", "").lower().startswith("digest "):
            return None
        req._digest_retried = True
        fp.close()
        return super().http_error_401(req, fp, code, msg, headers)


def collect(url, output, seconds, interval, stopped, fetch=None):
    if fetch is None:
        fetch = urlopen
    output.mkdir(exist_ok=False)
    previous, files = {}, {}
    boot = None
    sequence = total = 0
    start = time.monotonic()
    deadline = start + seconds
    with (output / "events.jsonl").open("x", buffering=1) as events:
        def event(stamp, **fields):
            row = dict(time=stamp, elapsed=round(time.monotonic() - start, 3), **fields)
            events.write(json.dumps(row) + "\n")

        try:
            while not stopped.is_set() and (remaining := deadline - time.monotonic()) > 0:
                stamp = time.time()
                try:
                    with fetch(url, timeout=min(3, remaining)) as response:
                        html = response.read(MAX_PAGE + 1)
                    if len(html) > MAX_PAGE:
                        raise ValueError("oversized /info response")
                    new_boot, windows, errors = parse_info(html)
                except HTTPError as exc:
                    exc.close()
                    event(stamp, error="HTTPError", status=exc.code)
                    if exc.code == 401:
                        raise OSError("HTTP 401: administrator login required or rejected; check --username and the password") from exc
                    if exc.code == 403:
                        raise OSError("HTTP 403: access to the thermostat Info page was denied") from exc
                    if 300 <= exc.code < 400:
                        raise OSError(f"HTTP {exc.code}: redirect refused; supply the final Info URL") from exc
                except (ValueError, OSError, HTTPException) as exc:
                    event(stamp, error=type(exc).__name__, detail=str(exc))
                else:
                    if new_boot != boot:
                        previous.clear()
                        boot = new_boot
                        event(stamp, boot=boot)
                    counts = {}
                    for direction, (count, window) in windows.items():
                        offset, chunk, reason = delta(previous.get(direction), count, window)
                        if reason:
                            sequence += 1
                            path = output / f"{sequence:03}-{direction}-{offset}.bin"
                            path.touch(exist_ok=False)
                            files[direction] = path
                            event(stamp, stream=path.name, offset=offset, reason=reason)
                        if chunk:
                            with files[direction].open("ab") as stream:
                                stream.write(chunk)
                            total += len(chunk)
                        previous[direction] = (count, window)
                        counts[direction] = count
                    event(stamp, **counts, errors=errors, completed=time.time())
                stopped.wait(max(0, min(interval, deadline - time.monotonic())))
        finally:
            event(time.time(), stopped=True, saved_bytes=total)
    return total


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("url", help="HTTP(S) /info URL")
    parser.add_argument("output", type=Path, help="new directory for raw segments and events.jsonl")
    parser.add_argument("--seconds", type=float, default=7200, help="capture duration (default 7200)")
    parser.add_argument("--interval", type=float, default=.5, help="seconds between reads (default 0.5)")
    parser.add_argument("--username", help="administrator username for HTTP Digest login")
    args = parser.parse_args(argv)
    parsed = urlsplit(args.url)
    if parsed.scheme not in ("http", "https") or not parsed.hostname:
        parser.error("supply an HTTP(S) URL")
    if parsed.username is not None or parsed.password is not None:
        parser.error("supply credentials separately from the URL using --username")
    if not all(math.isfinite(v) and v > 0 for v in (args.seconds, args.interval)):
        parser.error("--seconds and --interval must be positive finite durations")
    stopped = threading.Event()
    for sig in (signal.SIGINT, signal.SIGTERM):
        signal.signal(sig, lambda *_: stopped.set())
    try:
        fetch = None
        if args.username is not None:
            password = os.environ.get("WTHERMOSTAT_PASSWORD")
            if password is None:
                password = getpass.getpass("Thermostat administrator password: ")
            manager = HTTPPasswordMgrWithDefaultRealm()
            manager.add_password(None, args.url, args.username, password)
            fetch = build_opener(NoRedirect(), PanelDigest(manager)).open
        count = collect(args.url, args.output, args.seconds, args.interval, stopped, fetch)
    except OSError as exc:
        parser.exit(1, f"{exc}\n")
    if not count:
        parser.exit(1, "No UART bytes saved. See events.jsonl.\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
