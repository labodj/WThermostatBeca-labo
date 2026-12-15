"""Replay complete BHT UART recordings without connecting to a physical device.

The independent decoder supplies expected counts. The production C++ receiver
must agree for every chunk size, including a split across millis() rollover.
This opt-in check prints counts, never program bytes or temperature histories.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import subprocess
import sys
import tempfile

from native_support import BECA, ROOT, compile_program, method
from test_firmware_loop import build_panel, verify_reports
from test_mcu_protocol import McuProtocolTests

sys.path.insert(0, str(ROOT))
from arduino.decode_uart import decode_capture  # noqa: E402


def replay():
    return McuProtocolTests.serial_probe() + r"""
#include <iostream>
#include <iterator>
struct Replay : Probe {
    unsigned packets=0;
    void processSerialCommand(unsigned long now) {
        ++packets;
        Probe::processSerialCommand(now);
    }
""" + method(BECA, "serviceSerial") + r"""
};
int main(int argc, char** argv) {
    assert(argc==3);
    const bool incoming=!strcmp(argv[1],"MCU");
    const unsigned count=std::stoul(argv[2]);
    std::vector<byte> data(std::istreambuf_iterator<char>(std::cin), {});
    for (size_t chunk : {1U,2U,7U,19U,48U,127U,512U,1024U}) {
        Replay p;
        p.model.setByte(MODEL_BHT_002_GBLW);
        p.fanMode=nullptr;
        p.systemMode=nullptr;
        unsigned long now=ULONG_MAX-10;
        Serial.input.clear();
        Serial.position=0;
        for (size_t i=0;i<data.size();i+=chunk) {
            Serial.input.insert(Serial.input.end(),data.begin()+i,data.begin()+std::min(data.size(),i+chunk));
            p.serviceSerial(now++);
        }
        assert(p.receiveIndex==-1 && !p.receivingDataFromMcu && p.packets==count);
        if (incoming) {
            assert(!p.unknown);
        } else {
            // ESP transmissions looped back onto RX are not evidence of a live MCU.
            assert(!p.lastMcuReceived && !p.notifications && !p.receivedRequiredReports());
        }
    }
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--from-mcu", type=Path, nargs="+", default=[])
    parser.add_argument("--from-esp", type=Path, nargs="+", default=[])
    parser.add_argument("--check-state", action="store_true",
                        help="Also check the known BHT 0.5 °C reports against MQTT state and Info")
    args = parser.parse_args()
    if not (args.from_mcu or args.from_esp):
        parser.error("Provide at least one contiguous BHT capture")
    if args.check_state and not args.from_mcu:
        parser.error("--check-state requires a capture from the panel")
    counts = Counter()
    products = set()
    with tempfile.TemporaryDirectory(prefix="thermostat-uart-") as directory:
        path = Path(directory)
        binary = compile_program(path, "replay", replay())
        panel = build_panel(path) if args.check_state else None
        for sender, files in [("MCU", args.from_mcu), ("ESP", args.from_esp)]:
            for file in files:
                data = file.read_bytes()
                frames = 0
                reports = []
                for item in decode_capture(data):
                    if item["event"] != "frame" or "invalid_units_at" in item:
                        raise ValueError(f"{file.name} contains an incomplete frame or DP at {item['offset']}")
                    if sender == "MCU" and item["command"] == 1:
                        products.add(bytes.fromhex(item["payload"]).decode("ascii"))
                    if panel and sender == "MCU" and item["command"] == 7:
                        reports.extend((unit["id"], unit["type"], bytes.fromhex(unit["value"]))
                                       for unit in item["units"])
                    for unit in item.get("units", [{}]):
                        key = (sender, item["version"], item["command"], item["length"],
                               unit.get("id"), unit.get("type"), len(unit.get("value", "")) // 2)
                        counts[key] += 1
                    frames += 1
                if not frames:
                    raise ValueError(f"No data in {file.name}")
                subprocess.run([binary, sender, str(frames)], input=data, timeout=30, check=True)
                result = {"sender": sender, "bytes": len(data), "frames": frames, "chunk_sizes": 8}
                if panel and sender == "MCU":
                    if not reports:
                        raise ValueError(f"No status reports in {file.name}")
                    verify_reports(panel, reports)
                    result["checked_units"] = len(reports)
                print(json.dumps(result))
    print(json.dumps({"products": sorted(products)}))
    fields = ("sender", "version", "command", "length", "dp", "type", "size")
    for key, count in sorted(counts.items()):
        print(json.dumps(dict(zip(fields, key, strict=True)) | {"count": count}))


if __name__ == "__main__":
    main()
