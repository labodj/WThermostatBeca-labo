"""Round-trip firmware discovery through a disposable HA instance and Mosquitto.

No external broker address, HA directory or device ID is accepted. Run explicitly
with requirements-homeassistant-test.txt and a local Mosquitto 2 executable.
"""
import asyncio
import json
import logging
from pathlib import Path
import socket
import subprocess
import tempfile
import time
from unittest.mock import AsyncMock, patch

import paho.mqtt.client as paho
from homeassistant import bootstrap, config, core, loader
from homeassistant.components import mqtt
from homeassistant.helpers import device_registry as dr, entity_registry as er

from test_homeassistant import discovery_records
from test_firmware_loop import build_panel, transact


HOST = "127.0.0.1"
BASE = "home/room_A-1"
PREFIX = "room_A-1_"
COMMAND = BASE + "/cmnd/things/thermostat/properties/"
THERMOSTAT = BASE + "/stat/things/thermostat/properties"
NETWORK = BASE + "/stat/things/network/properties"
LWT = BASE + "/tele/LWT"
MCU = BASE + "/tele/mcu"
BIRTH = ("homeassistant/status", "online", False)
DIAGNOSTICS = {"mcu", "reset_reason", "free_heap"}
CONTROL = {"temperature": 21, "targetTemperature": 22, "mode": "heat", "action": "heating",
           "preset": "none", "locked": False, "switchBackToAuto": False}
NET = {"rssi": -46, "ip": "192.0.2.1", "resetReason": "Software/System restart", "freeHeap": 20048}


def port():
    with socket.socket() as sock:
        sock.bind((HOST, 0))
        return sock.getsockname()[1]


async def eventually(condition, seconds=12):
    async with asyncio.timeout(seconds):
        while not condition():  # noqa: ASYNC110 - predicates span HA registries and a separate broker
            await asyncio.sleep(.05)


class Broker:
    def __init__(self, path):
        self.port = port()
        self.path = path
        (path / "mosquitto.conf").write_text(
            f"listener {self.port} {HOST}\nallow_anonymous true\npersistence false\n")
        self.process = None
        self.observed = []
        self.client = paho.Client(paho.CallbackAPIVersion.VERSION2, protocol=paho.MQTTv311)
        self.client.on_message = lambda c, u, msg: self.observed.append(
            (msg.topic.removeprefix(COMMAND), msg.payload.decode(), msg.retain))
        self.client.on_connect = lambda *_: self.client.subscribe(
            [("homeassistant/status", 0), (BASE + "/cmnd/#", 0), ("lab/barrier", 0)])

    def start(self):
        self.process = subprocess.Popen(
            ["mosquitto", "-c", "mosquitto.conf"], cwd=self.path,
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):
            if self.process.poll() is not None:
                raise RuntimeError("The temporary loopback broker could not start")
            try:
                with socket.create_connection((HOST, self.port), timeout=.5):
                    return
            except ConnectionRefusedError:
                time.sleep(.025)
        raise TimeoutError("Temporary broker startup timed out")

    def stop(self):
        if self.process is not None:
            self.process.terminate()
            self.process.wait(timeout=5)
            self.process = None

    def send(self, records):
        for topic, value in records.items():
            payload = json.dumps(value) if isinstance(value, dict) else value
            sent = self.client.publish(topic, payload, qos=1, retain=topic != "lab/barrier")
            sent.wait_for_publish(3)
            assert sent.is_published(), topic

    async def publish(self, records):
        # Waiting for QoS1 acknowledgement must never block the HA event loop.
        await asyncio.to_thread(self.send, records)


async def commands(hass, broker, entries, fan_coil, step):
    expected = []
    start = len(broker.observed)

    async def command(entity, service, field, value, **arguments):
        entity_id = entries()[entity].entity_id
        await hass.services.async_call(entity_id.split(".")[0], service,
                                       {"entity_id": entity_id, **arguments}, blocking=True)
        expected.append((field, value, False))

    temperature = 20 if step == 1 else 20.5
    await command("climate", "set_temperature", "targetTemperature", temperature, temperature=temperature)
    if fan_coil:
        for fan in ("auto", "low", "medium", "high"):
            await command("climate", "set_fan_mode", "fanMode", fan, fan_mode=fan)
    for mode in (("heat", "cool", "fan_only") if fan_coil else ("heat", "auto")):
        await command("climate", "set_hvac_mode", "mode", mode, hvac_mode=mode)
    for preset in (("scheduler", "away", "none") if fan_coil else ("away", "none")):
        await command("climate", "set_preset_mode", "preset", preset, preset_mode=preset)
    await command("climate", "set_hvac_mode", "mode", "off", hvac_mode="off")
    for switch, field in (("keypad_lock", "locked"), ("resume_schedule", "switchBackToAuto")):
        await command(switch, "turn_on", field, "true")
        await command(switch, "turn_off", field, "false")

    def observed():
        return [(field, float(value) if field == "targetTemperature" else value, retained)
                for field, value, retained in broker.observed[start:] if "/" not in field]

    await eventually(lambda: len(observed()) >= len(expected))
    assert observed() == expected, observed()
    # A subscriber on a live session cannot infer whether a command was sent
    # retained. Renew the subscription and wait for an ordered marker instead.
    broker.client.subscribe(BASE + "/cmnd/#")
    await broker.publish({"lab/barrier": "done"})
    await eventually(lambda: ("lab/barrier", "done", False) in broker.observed[start:])
    assert observed() == expected
    return [(field, payload) for field, payload, _ in broker.observed[start:] if "/" not in field]


async def verify(hass, entry, broker, cases, panel):
    registry = er.async_get(hass)
    devices = dr.async_get(hass)

    def entries():
        return {e.unique_id.removeprefix(PREFIX): e
                for e in er.async_entries_for_config_entry(registry, entry.entry_id)}

    def state(key):
        entity = entries().get(key)
        return hass.states.get(entity.entity_id) if entity else None

    def summary():
        return {key: ("disabled" if entity.disabled_by else state(key).state if state(key) else "missing")
                for key, entity in entries().items()}

    def ids():
        return {k: (e.entity_id, e.device_id) for k, e in entries().items() if k != "floorsensor"}

    def climate():
        return state("climate").attributes if state("climate") else {}

    def reflected(snapshot):
        attrs = climate()
        return (summary()["climate"] == snapshot["mode"]
                and attrs.get("temperature") == snapshot["targetTemperature"]
                and attrs.get("current_temperature") == snapshot["temperature"]
                and attrs.get("hvac_action") == snapshot["action"]
                and attrs.get("preset_mode") == snapshot["preset"]
                and attrs.get("fan_mode") == snapshot.get("fanMode")
                and summary()["keypad_lock"] == ("on" if snapshot["locked"] else "off")
                and summary()["resume_schedule"] == ("on" if snapshot["switchBackToAuto"] else "off"))

    total = 0
    original = None
    for case, frames in enumerate(cases):
        fan_coil = case >= 12
        step = (.1, .5, 1)[case // 4 % 3]
        floor = bool(case & 2) and not fan_coil
        online = bool(case & 1)
        ctrl = dict(CONTROL)
        if fan_coil:
            ctrl["fanMode"] = "low"
        if floor:
            ctrl["floorTemperature"] = 24
        assert frames[MCU] == ("Online" if online else "Offline")
        await broker.publish(frames)
        await broker.publish({LWT: "Online", NETWORK: NET})
        await eventually(lambda floor=floor: len(entries()) == 9 + floor and
                         len(set(e.device_id for e in entries().values())) == 1)
        if original is None:
            original = ids()
        assert ids() == original
        assert {k for k, e in entries().items() if e.disabled_by and not state(k)} == DIAGNOSTICS
        if not online:
            await eventually(lambda floor=floor: list(summary().values()).count("unavailable") == 4 + floor)
            assert summary()["ip"] == NET["ip"]
            await broker.publish({MCU: "Online"})
        await broker.publish({THERMOSTAT: ctrl})
        await eventually(lambda step=step: climate().get("target_temp_step") == step and
                         climate().get("temperature") == 22 and climate().get("hvac_action") == "heating" and
                         all(v not in ("unavailable", "unknown", "missing") for v in summary().values()))
        assert climate()["min_temp"] == (10 if fan_coil else 5) and climate()["max_temp"] == 35
        assert set(climate()["hvac_modes"]) == ({"heat", "cool", "fan_only", "off"} if fan_coil
                                               else {"heat", "auto", "off"})
        if floor:
            assert float(summary()["floorsensor"]) == 24
        captured = await commands(hass, broker, entries, fan_coil, step)
        total += len(captured)
        # HA must not optimistically echo writes. Replay the broker's exact
        # payloads through the firmware and return only UART-confirmed states.
        assert climate()["temperature"] == 22 and summary()["keypad_lock"] == "off"
        result = await asyncio.to_thread(transact, panel, case, captured)
        assert all(result[0][1].get(key) == value for key, value in ctrl.items())
        for (field, payload), (points, snapshot) in zip(captured, result[1:], strict=True):
            requested = json.loads(payload) if field in ("locked", "switchBackToAuto", "targetTemperature") else payload
            assert snapshot[field] == requested, (case, field, requested, points, snapshot)
            await broker.publish({THERMOSTAT: snapshot})
            try:
                await eventually(lambda snapshot=snapshot: reflected(snapshot))
            except TimeoutError as error:
                raise AssertionError((case, field, payload, snapshot, summary(), climate())) from error
        await broker.publish({THERMOSTAT: ctrl | {"action": "idle", "targetTemperature": 20,
                                                 "locked": True, "switchBackToAuto": True}})
        await eventually(lambda: climate().get("temperature") == 20 and climate().get("hvac_action") == "idle"
                         and summary()["keypad_lock"] == summary()["resume_schedule"] == "on")
        await broker.publish({THERMOSTAT: ctrl | {"targetTemperature": None, "action": None, "preset": "away",
                                                 "temperature": None, "floorTemperature": None}})
        await eventually(lambda floor=floor: climate().get("preset_mode") == "away" and
                         climate().get("temperature") is None and climate().get("hvac_action") is None and
                         climate().get("current_temperature") is None and summary()["sensor"] == "unknown" and
                         (not floor or summary()["floorsensor"] == "unknown"))
        print(f"PASS case {case:02} {'BAC' if fan_coil else 'BHT'} {step} floor={floor} online={online}",
              flush=True)

    print(f"PASS {total} HA commands through firmware, UART replies and HA state, plus subscription renewals", flush=True)
    await eventually(lambda: BIRTH in broker.observed, 20)
    # Exercise registry drift strictly inside this disposable instance.
    device_id = entries()["climate"].device_id
    current = devices.async_get(device_id).sw_version
    assert current == json.loads(next(v for t, v in frames.items() if "/climate/" in t))["dev"]["sw"]
    devices.async_update_device(device_id, sw_version="stale-lab-record")
    await broker.publish(frames)
    await asyncio.sleep(.8)
    print("Registry restored by identical config:", devices.async_get(device_id).sw_version == current)
    for key in DIAGNOSTICS:
        registry.async_update_entity(entries()[key].entity_id, disabled_by=None)
    await broker.publish({THERMOSTAT: ctrl})
    await hass.config_entries.async_reload(entry.entry_id)
    await eventually(lambda: mqtt.is_connected(hass) and len(entries()) == 9 and
                     all(v not in ("disabled", "unavailable", "missing", "unknown") for v in summary().values()), 20)
    assert devices.async_get(device_id).sw_version == current and ids() == original
    assert summary()["mcu"] == "on" and int(summary()["free_heap"]) == NET["freeHeap"]
    assert summary()["reset_reason"] == NET["resetReason"]
    await broker.publish({MCU: "Offline"})
    await eventually(lambda: summary()["mcu"] == "off" and list(summary().values()).count("unavailable") == 4)
    await broker.publish({LWT: "Offline"})
    await eventually(lambda: set(summary().values()) == {"unavailable"})
    await broker.publish({LWT: "Online", MCU: "Online"})
    await eventually(lambda: summary()["mcu"] == "on" and summary()["climate"] == "heat")
    print("PASS diagnostics opt-in, registry reload and independent MCU / LWT recovery", flush=True)

    # Reconnect to an empty broker. Check for fresh, deliberately different
    # readings because HA can briefly present a cached value on reconnect.
    await eventually(lambda: broker.observed.count(BIRTH) >= 2, 20)
    await asyncio.to_thread(broker.stop)
    await eventually(lambda: not mqtt.is_connected(hass) and "unavailable" in summary().values())
    start = len(broker.observed)
    await asyncio.to_thread(broker.start)
    await eventually(lambda: mqtt.is_connected(hass) and broker.client.is_connected(), 30)
    await eventually(lambda: BIRTH in broker.observed[start:], 20)
    print("After broker restart, before reseed:", summary(), flush=True)
    await asyncio.sleep(1.05)
    await broker.publish(dict(reversed(frames.items())))
    await asyncio.sleep(1.05)
    await broker.publish({LWT: "Online", NETWORK: NET | {"freeHeap": 20336},
                          THERMOSTAT: ctrl | {"targetTemperature": 19, "action": "idle"}})
    await eventually(lambda: climate().get("temperature") == 19 and climate().get("hvac_action") == "idle"
                     and summary()["free_heap"] == "20336" and summary()["mcu"] == "on")
    assert ids() == original
    await broker.publish({t: "" for t in frames if t.endswith(tuple(f"_{k}/config" for k in DIAGNOSTICS))})
    await eventually(lambda: len(entries()) == 6)
    assert ids() == {k: v for k, v in original.items() if k not in DIAGNOSTICS}
    print("PASS broker restart without persistence, birth, fresh state and removal with stable IDs")


async def probe(path, broker, cases, panel):
    hass = core.HomeAssistant(str(path))
    loader.async_setup(hass)
    hass.config.skip_pip = True
    settings = {"homeassistant": {"name": "Offline test", "country": "IT", "latitude": 43.0,
                                  "longitude": 12.0, "elevation": 100, "time_zone": "Europe/Rome",
                                  "unit_system": "metric"},
                "http": {"server_host": [HOST], "server_port": port()}}
    integrations = {"websocket_api", "network", "repairs", "api", "auth", "system_log"}
    try:
        # Keep the application, MQTT integration, discovery and registries real.
        # Limit only bootstrap integrations and the configuration file location.
        with patch.object(bootstrap, "DEFAULT_INTEGRATIONS", integrations), \
             patch.object(config, "async_hass_config_yaml", AsyncMock(return_value=settings)):
            assert await bootstrap.async_from_config_dict(settings, hass)
            await hass.async_start()
            flow = await hass.config_entries.flow.async_init("mqtt", context={"source": "user"})
            assert flow["step_id"] == "broker"
            result = await hass.config_entries.flow.async_configure(
                flow["flow_id"], {"broker": HOST, "port": broker.port,
                                  "other_settings": {"set_client_cert": False, "set_ca_cert": "off"}})
            assert result["type"] == "create_entry", result.get("errors")
            await eventually(lambda: mqtt.is_connected(hass))
            await verify(hass, result["result"], broker, cases, panel)
    finally:
        await hass.async_stop()


def main():
    if not __debug__:
        raise RuntimeError("Run with assertions enabled")
    cases = [{} for _ in range(24)]
    for index, topic, retained, payload in discovery_records():
        if index < len(cases):
            assert retained
            cases[index][topic] = payload
    with tempfile.TemporaryDirectory(prefix="thermostat-ha-") as directory:
        path = Path(directory)
        panel = build_panel(path)
        broker = Broker(path)
        try:
            broker.start()
            broker.client.connect(HOST, broker.port, keepalive=20)
            broker.client.loop_start()
            asyncio.run(asyncio.wait_for(probe(path, broker, cases, panel), 300))
        finally:
            broker.client.disconnect()
            broker.client.loop_stop()
            broker.stop()


if __name__ == "__main__":
    logging.basicConfig(level=logging.WARNING)
    main()
