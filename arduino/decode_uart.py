"""Inspect completed raw Beca/Tuya UART captures, one JSON record per line."""

import argparse
import json
import mmap
import os
from pathlib import Path


def decode_capture(data):
    pos = 0
    while pos < len(data):
        start = data.find(b"\x55\xaa", pos)
        if start < 0:
            start = len(data)
        if start > pos:
            yield {"offset": pos, "event": "unframed", "bytes": start - pos}
        if start == len(data):
            break
        if len(data) - start < 6:
            yield {"offset": start, "event": "short_header", "bytes": len(data) - start}
            break

        length = int.from_bytes(data[start + 4:start + 6], "big")
        checksum_at = start + 6 + length
        record = {"offset": start, "version": data[start + 2],
                  "command": data[start + 3], "length": length}
        if checksum_at >= len(data):
            yield {**record, "event": "incomplete_candidate"}
        elif sum(data[start:checksum_at]) & 255 != data[checksum_at]:
            yield {**record, "event": "bad_checksum"}
        else:
            payload = data[start + 6:checksum_at]
            record.update(event="frame", payload=payload.hex(), checksum=data[checksum_at])
            if record["command"] in (6, 7):
                units = []
                cursor = 0
                while cursor < length:
                    if length - cursor < 4:
                        break
                    size = int.from_bytes(payload[cursor + 2:cursor + 4], "big")
                    end = cursor + 4 + size
                    if end > length:
                        break
                    units.append({"id": payload[cursor], "type": payload[cursor + 1],
                                  "value": payload[cursor + 4:end].hex()})
                    cursor = end
                record["units"] = units
                if cursor < length or not units:
                    record["invalid_units_at"] = cursor
            yield record
            pos = checksum_at + 1
            continue
        # A corrupt length can span another good frame. Search again at the next byte.
        pos = start + 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--from-mcu", type=Path, help="Raw bytes sent by the thermostat MCU")
    parser.add_argument("--from-esp", type=Path, help="Raw bytes sent by the Wi-Fi module")
    args = parser.parse_args()
    if not (args.from_mcu or args.from_esp):
        parser.error("supply at least one capture")
    for sender, path in (("MCU", args.from_mcu), ("ESP", args.from_esp)):
        if path is None:
            continue
        with path.open("rb") as stream:
            if not os.fstat(stream.fileno()).st_size:
                continue
            with mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as data:
                for record in decode_capture(data):
                    print(json.dumps({"sender": sender, **record}))


if __name__ == "__main__":
    main()
