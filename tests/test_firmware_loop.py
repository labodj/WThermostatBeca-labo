"""Route incoming MQTT through the real thermostat and a responding UART panel."""
from itertools import combinations, permutations, product
import json
import os
from pathlib import Path
import random
import subprocess
import tempfile
import unittest

from native_support import NETWORK, ROOT, compile_program, method


def build_panel(path):
    source = (ROOT / "tests/native/thermostat.cpp").read_text()
    # WBecaDevice includes the Wi-Fi header but uses the network through WNetwork.
    (path / "ESP8266WiFi.h").touch()
    methods = ("mqttStatePrefix", "mqttCallback", "handleDeviceStateChange", "mqttSendDeviceState",
               "handleDevicesChangedPropertiesMQTT", "publishProperty")
    source = source.replace("// @network", "\n".join(method(NETWORK, name) for name in methods))
    return compile_program(path, "thermostat", source)


def transact(binary, case, commands):
    """Return one initial state, then (outgoing DP ids, confirmed JSON) per command."""
    commands = list(commands)
    stream = "".join(f"{key} {value}\n" for key, value in commands)
    out = subprocess.run([binary, str(case)], input=stream, stdout=subprocess.PIPE,
                         check=True, text=True, timeout=30)
    records = []
    for line in out.stdout.splitlines():
        ids, state = line.split("\t")
        records.append((tuple(int(i) for i in ids.split(",") if i), json.loads(state)))
    if len(records) != len(commands) + 1:
        raise AssertionError("Missing or unexpected firmware replies")
    return records


def verify_reports(binary, units):
    """Compare BHT half-degree reports with the public state, one DP at a time."""
    commands = []
    for dp, kind, value in units:
        commands.append(("@report", (bytes([dp, kind]) + len(value).to_bytes(2) + value).hex()))
        if dp == 0x65:
            commands.append(("@read-program", "-"))
    # Fixture 30 has a low heating input, a floor channel and a fixed Monday
    # noon clock. Do not infer the original installation's GPIO or wall time.
    results = iter(transact(binary, 30, commands)[1:])
    manual = scheduled = 22
    expected = {"deviceOn": True, "schedulesMode": "off", "locked": False, "ecoMode": False,
                "temperature": 21, "floorTemperature": 24}
    for index, (dp, _, value) in enumerate(units):
        writes, state = next(results)
        raw = int.from_bytes(value, "big", signed=True)
        if dp in (1, 5, 6):
            expected[{1: "deviceOn", 5: "ecoMode", 6: "locked"}[dp]] = bool(raw)
        elif dp == 2:
            manual = raw / 2
        elif dp == 3:
            expected["temperature"] = raw / 2 if 0 <= raw <= 100 else None
        elif dp == 4:
            expected["schedulesMode"] = "off" if raw else "auto"
        elif dp == 0x65:
            program = {}
            # Before Monday's first period the last Sunday value carries over.
            scheduled = value[-1] / 2
            for i in range(18):
                minute, hour, temp = value[i * 3:i * 3 + 3]
                key = "wau"[i // 6] + str(i % 6 + 1)
                program[key + "h"] = f"{hour:02}:{minute:02}"
                program[key + "t"] = temp / 2
                terminal = i == 5 and not (hour or minute) and any(value[12:14])
                if i < 6 and not terminal and hour * 60 + minute <= 720:
                    scheduled = temp / 2
            if next(results) != ((), program):
                raise AssertionError(f"Program mismatch at report {index}")
        elif dp == 0x66:
            expected["floorTemperature"] = raw / 2 if 0 <= raw <= 198 else None
        elif dp not in (0x67, 0x68):  # Diagnostic flags checked by the Info renderer.
            raise AssertionError(f"Unexpected BHT DP {dp:02x}")
        auto = expected["schedulesMode"] == "auto"
        expected["mode"] = ("auto" if auto else "heat") if expected["deviceOn"] else "off"
        expected["preset"] = "away" if expected["ecoMode"] else "none"
        expected["targetTemperature"] = None if expected["ecoMode"] else scheduled if auto else manual
        expected["action"] = "idle" if expected["deviceOn"] else "off"
        differences = [key for key, v in expected.items() if key not in state or state[key] != v]
        if writes or differences:
            raise AssertionError(f"Report {index} DP {dp:02x}: unexpected writes {writes}, fields {differences}")


def command_batches(options, extended):
    """Keep all orderings of a command together so their results can be compared."""
    for count in ((2, 3) if extended else (2,)):
        for keys in combinations(options, count):
            for values in product(*(options[k] for k in keys)):
                yield list(permutations(zip(keys, values, strict=True)))
    if extended:
        # Exhaustive ordering gets factorially expensive. Sample progressively
        # larger commands with the same seed across both host ABIs.
        rng = random.Random(20261215)
        options = dict(options, locked=[True, False])
        for count in range(4, len(options) + 1):
            for _ in range(90):
                group = [(k, rng.choice(options[k])) for k in rng.sample(list(options), count)]
                yield [group, group[::-1]] + [rng.sample(group, count) for _ in range(6)]


class FirmwareLoopTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        directory = tempfile.TemporaryDirectory(prefix="thermostat-panel-")
        cls.addClassCleanup(directory.cleanup)
        cls.binary = build_panel(Path(directory.name))

    def test_invalid_saved_model_keeps_panel_local(self):
        # A legacy EEPROM image can carry a model byte that the form would reject.
        for case, model in ((5, 2), (17, 127), (29, 254), (65, 255)):
            with self.subTest(case=case, model=model):
                result = subprocess.run([self.binary, str(case), str(model)], check=True,
                                        capture_output=True, timeout=5)
                self.assertEqual(result.stdout, b"")

    def test_confirmed_properties(self):
        for case in range(0, 24, 2):
            with self.subTest(case=case):
                conflict = '{"mode":"auto","targetTemperature":21}' if case < 12 else '{"mode":"heat","systemMode":"cool"}'
                states = transact(self.binary, case, [
                    ("-", conflict), ("-", '{"mode":"off","mode":"heat"}'),
                    ("?locked", "true"), ("!locked", "false"), ("locked", "false"),
                    ("preset", "away"), ("preset", "none"), ("switchBackToAuto", "true"),
                ])
                initial = states[0]
                self.assertEqual(states[1:3], [initial, initial])
                self.assertEqual(initial[1]["mode"], "heat")
                self.assertEqual(initial[1]["action"], "heating")
                self.assertEqual("floorTemperature" in initial[1], case < 12 and bool(case & 2))
                self.assertEqual("fanMode" in initial[1], case >= 12)
                # The readback distinguishes a lost echo from a lost control frame.
                self.assertEqual([s[0] for s in states[3:6]], [(6,), (6,), (6,)])
                self.assertEqual([s[1]["locked"] for s in states[3:6]], [True, True, False])
                self.assertEqual(states[6][0], (5,))
                self.assertIsNone(states[6][1]["targetTemperature"])
                self.assertIsNone(states[6][1]["action"])
                self.assertEqual(states[7][1]["targetTemperature"], 22)
                self.assertEqual(states[8][0], ())
                self.assertTrue(states[8][1]["switchBackToAuto"])

    def test_report_projection(self):
        program = bytes(x for i in range(18) for x in (0, (i % 6) * 4, 33 + i))
        verify_reports(self.binary, [
            (1, 1, bytes([0])), (2, 2, (37).to_bytes(4)), (3, 2, (138).to_bytes(4)),
            (4, 4, bytes([0])), (5, 1, bytes([1])), (6, 1, bytes([1])), (0x65, 0, program),
            (0x66, 2, (242).to_bytes(4)), (0x67, 4, bytes([1])), (0x68, 1, bytes([1])),
            (1, 1, bytes([1])), (5, 1, bytes([0])), (4, 4, bytes([1])),
            (3, 2, (39).to_bytes(4)), (0x66, 2, (41).to_bytes(4)),
        ])

    def test_first_program_after_panel_restart(self):
        for case in range(0, 24, 2):
            with self.subTest(case=case):
                samples = transact(self.binary, case, [
                    ("targetTemperature", "19"), ("schedulesMode", "auto"),
                    ("@restart", "same"), ("@restart", "late"), ("@program", "deliver"),
                ])
                # Check the first snapshot, before the next 1 Hz clock tick.
                self.assertEqual([s[1]["targetTemperature"] for s in samples], [22, 19, 22, 22, None, 22])
                self.assertTrue(all(s[1]["schedulesMode"] == "auto" for s in samples[2:]))

    def test_readback_while_mqtt_trace_yields(self):
        for case in range(0, 24, 2):
            with self.subTest(case=case):
                initial, locked, restored = transact(self.binary, case, [("~locked", "true"), ("~locked", "false")])
                self.assertEqual((locked[0], restored[0]), ((6,), (6,)))
                self.assertTrue(locked[1]["locked"])
                self.assertEqual(restored[1], initial[1])

    def test_counter_step_during_relay_transition(self):
        for event in ("@counter-step", "@counter-wait"):
            # Include both legs of a temporary microsecond carry at relay release.
            for step in (3758096, 4273997, -4294967, 2000):
                samples = transact(self.binary, 29, [
                    ("@pin", "1"), (event, str(step)), (event, str(-step)),
                ])
                self.assertEqual([s["action"] for _, s in samples], ["idle", "heating", "idle", "heating"])
                self.assertTrue(all(not ids for ids, _ in samples))

    def test_counter_step_preserves_real_mcu_silence(self):
        samples = transact(self.binary, 29, [("@pin", "1"), ("@counter-silence", "3758096")])
        self.assertEqual(samples[-1][1]["action"], "idle")

    def test_relay_feedback(self):
        # Adding 24 monitors heating and adding 48 monitors cooling.
        records = transact(self.binary, 29, [("@pin", "1"), ("preset", "away"), ("@pin", "0")])
        self.assertEqual([s["action"] for _, s in records], ["idle", "heating", "heating", "idle"])
        self.assertTrue(all(s["actionSource"] == "gpio" for _, s in records))
        self.assertIsNone(records[2][1]["targetTemperature"])
        for case, observed, selected, other in [(41, "heating", "heat", "cool"), (65, "cooling", "cool", "heat")]:
            with self.subTest(case=case):
                samples = transact(self.binary, case, [
                    ("mode", selected), ("@pin", "1"), ("mode", other), ("@pin", "0"),
                    ("mode", "fan_only"), ("@pin", "1"), ("mode", "off"), ("@pin", "0"),
                ])[1:]
                self.assertEqual([s["action"] for _, s in samples],
                                 ["idle", observed, observed, None, None, observed, observed, "off"])
                self.assertEqual([s["state"] for _, s in samples],
                                 ["off", observed, observed, "off", "off", observed, observed, "off"])
                self.assertTrue(all(s["actionSource"] == "gpio" for _, s in samples))
        records = transact(self.binary, 7, [("@sensor", "missing"), ("@sensor", "connected")])
        self.assertEqual(records[0], records[2])
        self.assertTrue(all(records[1][1][field] is None
                            for field in ("temperature", "floorTemperature", "state", "action")))

    def test_end_of_heating_while_mqtt_is_offline(self):
        # A BHT can report 18 °C just before or after the relay drops.
        # In either order the GPIO is authoritative, even with no subscribers.
        below = ("@report", "0302000400000023")  # 17.5 °C
        reached = ("@report", "0302000400000024")
        stop = ("@heat-offline", "0")
        for first, last in ((stop, reached), (reached, stop)):
            with self.subTest(first=first[0]):
                samples = transact(self.binary, 29, [
                    ("targetTemperature", "18"), below, ("@heat-offline", "1"), first, last,
                    ("@restart", "same"),
                ])
                self.assertEqual(samples[3][1]["action"], "heating")
                self.assertEqual(samples[4][1]["action"], "idle" if first == stop else "heating")
                self.assertEqual(samples[5][1]["temperature"], 18)
                self.assertEqual([s["action"] for _, s in samples[5:]], ["idle", "idle"])
                self.assertTrue(all(not ids and s["targetTemperature"] == 18 for ids, s in samples[2:]))

    def test_json_command_order(self):
        extended = os.environ.get("WTHERMOSTAT_EXTENDED") == "1"
        for case in (5, 17):
            bac = case >= 12
            options = {"mode": ["heat", "off"] + (["cool", "fan_only"] if bac else ["auto"]),
                       "ecoMode": [True, False], "deviceOn": [True, False], "targetTemperature": [21, 22],
                       "holdState": ["manual", "scheduler", "eco", "off"], "schedulesMode": ["off", "auto"],
                       "preset": ["none", "away"] + (["scheduler"] if bac else [])}
            if bac:
                options.update(systemMode=["cool", "heat", "fan_only"], fanMode=["low", "medium", "auto", "high"])
            groups = list(command_batches(options, extended))
            auto, eco, off = {"schedulesMode": "auto"}, {"ecoMode": True}, {"mode": "off"}
            for start in ([], [off], [eco], [auto], [auto, eco], [auto, off], [auto, eco, off]):
                with self.subTest(case=case, start=start):
                    reset = [{"mode": "heat"}, {"locked": False}, {"preset": "none"}, {"targetTemperature": 22},
                             {"schedulesMode": "off"}] + ([{"fanMode": "low"}] if bac else []) + start
                    # Bound subprocess input and decoded state history even in extended runs.
                    for offset in range(0, len(groups), 100):
                        batch = groups[offset:offset + 100]
                        stream = (("-", json.dumps(body, separators=(",", ":")))
                                  for orders in batch for order in orders for body in [*reset, dict(order)])
                        data = transact(self.binary, case, stream)
                        pos = 0
                        for orders in batch:
                            reference = None
                            for order in orders:
                                pos += len(reset) + 1
                                self.assertEqual(data[pos-1][1], data[len(reset)][1], "Different initial state")
                                ids, state = data[pos]
                                self.assertEqual(len(ids), len(set(ids)), order)
                                outcome = (sorted(ids), state)
                                if reference is None:
                                    reference = outcome
                                self.assertEqual(outcome, reference, order)
