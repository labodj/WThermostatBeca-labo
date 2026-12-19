// Real WBecaDevice constructor, UART receiver, property callbacks, MQTT
// dispatcher and serializers. Only the board and transport are simulated.
#include "Arduino.h"
#include "Stream.h"
#include <map>
#include <iostream>
#include "lib/WAdapter/WAdapter/WHtmlPages.h"
#include "lib/WAdapter/WAdapter/WSettings.h"
#include "WThermostat/WClockTypes.h"
#define W_CLOCK_H
#define VERSION "native"
#define constrain(x, lo, hi) std::min(int(hi), std::max(int(lo), int(x)))
enum { INPUT, OUTPUT, INPUT_PULLUP, HIGH, LOW, HTTP_GET, HTTP_POST };
bool relay = false;
int digitalRead(int) {
    return relay;
}
void pinMode(int, int) {}
void digitalWrite(int, int) {}
struct AsyncWebServerRequest {
    int method() { return HTTP_GET; }
    template <class... T> void send_P(T...) {}
    struct Field {
        String value() const { return ""; }
    };
    Field *getParam(const char *, bool) { return nullptr; }
    bool hasParam(const char *, bool) { return false; }
    template <class... T> void send(T...) {}
    void redirect(const char *, int) {}
};
struct AsyncWebServer {
    template <class... T> void on(T...) {}
};
String getValueOrEmpty(AsyncWebServerRequest *, const char *) {
    return "";
}
#include "lib/WAdapter/WAdapter/WDevice.h"
#include "lib/WAdapter/WAdapter/WJsonParser.h"
constexpr const char *MQTT_CMND = "cmnd", *MQTT_STAT = "stat", *MQTT_TELE = "tele",
                     *APPLICATION_JSON = "application/json", *PROP_IDX = "idx";
struct WClock {
    bool valid = true;
    uint32_t now = 345600 + 12 * 3600; // Monday
    bool isValidTime() const { return valid; }
    unsigned getHours() const { return now / 3600 % 24; }
    unsigned getMinutes() const { return now / 60 % 60; }
    unsigned getSeconds() const { return now % 60; }
    uint32_t sampledLocalTime() const { return now; }
    unsigned getWeekDay() const { return (now / 86400 + 4) % 7; }
    unsigned getEpochTime() const { return now; }
    unsigned getEpochTimeLocal() const { return now; }
    void BreakTime(unsigned, TIME_T &) {}
};
constexpr unsigned SIZE_JSON_PACKET = 3096;
constexpr const char *URI_CONFIG = "/config", *CT_TEXT_PLAIN = "text/plain";
struct WNetwork {
    Print output;
    WLog logger{0, 0, &output};
    WLog *wlog = &logger;
    WSettings settings{&logger, 0xf1, false};
    WStringStream stream{SIZE_JSON_PACKET};
    WDevice *firstDevice = nullptr;
    String firmwareVersion = VERSION;
    WLog *log() { return &logger; }
    WSettings *getSettings() { return &settings; }
    WSettings *getSettingsOld() { return nullptr; }
    bool isDebug() { return false; }
    void setDesiredModeAp() {}
    void setDesiredModeFallback() {}
    void setDesiredModeStation() {}
    void setPageStatus(WCheckedPrint *, int) {}
    template <class... T> void sendJson(T...) {}
    const char *getIdx() { return "room_A-1"; }
    const char *getCsrfToken() { return "fixture"; }
    const char *getApplicationName() { return "WThermostat"; }
    String getMacAddress() { return "02:11:22:33:44:55"; }
    String getFirmwareVersion() { return firmwareVersion; }
    struct Address {
        String toString() { return "192.0.2.1"; }
    };
    Address getDeviceIp() { return {}; }
    bool mqtt = true;
    bool isMqttConnected() { return mqtt; }
    bool isSupportingMqtt() { return true; }
    bool isSupportingMqttSingleValues() { return false; }
    void disconnectMqtt() { mqtt = false; }
    void requestHassDiscovery() {}
    WDevice *getDeviceById(const char *id) { return !strcmp(id, "thermostat") ? firstDevice : nullptr; }
    WStringStream *getMQTTResponseStream() {
        stream.flush();
        return &stream;
    }
    const char *getMqttTopic() { return "home/room_A-1"; }
    std::map<std::string, std::string> messages;
    bool publishMqtt(const char *topic, const char *payload, bool = false) {
        if (!mqtt) return false;
        messages[topic] = payload;
        return true;
    }
    bool publishMqtt(const char *topic, WStringStream *data, bool retain = false) {
        return !data->overflowed() && publishMqtt(topic, data->c_str(), retain);
    }
    // @network
};
#include "WThermostat/WBecaDevice.h"

using Bytes = std::vector<byte>;
struct Panel {
    WNetwork network;
    WClock clock;
    WBecaDevice device{&network, &clock};
    std::map<byte, Bytes> points;
    const bool bac;
    const int scale;
    const std::string base = std::string(network.getMqttTopic()) + "/stat/things/thermostat/";

    static void frame(byte command, const Bytes &data) {
        Bytes packet{0x55, 0xaa, 1, command, byte(data.size() >> 8), byte(data.size())};
        packet.insert(packet.end(), data.begin(), data.end());
        byte sum = 0;
        for (byte b : packet)
            sum += b;
        packet.push_back(sum);
        Serial.input.insert(Serial.input.end(), packet.begin(), packet.end());
    }
    Bytes value(byte id, int degrees) const {
        return {id, 2, 0, 4, 0, 0, byte((degrees * scale) >> 8), byte(degrees * scale)};
    }
    void tick(unsigned ms = 50) {
        testMillis += ms;
        testRtc += ms * 1000U / 6U;
        device.loop(wMillis());
        assert(Serial.position == Serial.input.size());
        Serial.position = 0;
        Serial.input.clear();
    }
    void refresh() {
        if (!device.lastStateNotify && device.isDeviceStateComplete())
            network.handleDeviceStateChange(&device);
        network.handleDevicesChangedPropertiesMQTT();
        network.handleDevicesChangedPropertiesMQTT();
    }
    void report() {
        Bytes data;
        for (const auto &item : points)
            data.insert(data.end(), item.second.begin(), item.second.end());
        frame(7, data);
    }
    // Consume real UART packets, never an internal C++ property. Emulate the
    // panel accepting only the configured DPs and reflecting each one once.
    std::string deliver(char fault = 0) {
        Bytes sent;
        Serial.output.swap(sent);
        std::string ids;
        for (size_t pos = 0; pos < sent.size();) {
            assert(sent.size() - pos >= 7 && sent[pos] == 0x55 && sent[pos + 1] == 0xaa &&
                   sent[pos + 2] == 0);
            size_t end = pos + 6 + sent[pos + 4] * 256 + sent[pos + 5];
            assert(end < sent.size());
            byte checksum = 0;
            for (size_t i = pos; i < end; ++i)
                checksum += sent[i];
            assert(checksum == sent[end]);
            Bytes payload(sent.begin() + pos + 6, sent.begin() + end);
            switch (sent[pos + 3]) {
            case 0:
                frame(0, {1});
                break;
            case 1: {
                // This PID was observed at 0.5 °C only. A 0.1 °C wire value
                // of 210 exceeds its documented DP 3 limit of 100.
                std::string product = bac ? "fixture-BAC" : scale == 2 ? "IAYz2WK1th0cMLmL1.0.0" : "fixture-BHT";
                frame(1, {product.begin(), product.end()});
                break;
            }
            case 2:
                frame(2, {});
                break;
            case 8:
                report();
                break;
            case 6: {
                assert(!device.isDeviceStateComplete() && payload.size() >= 5);
                byte id = payload[0];
                assert(id == 1 || id == 2 || id == 4 || id == 5 || id == 6 ||
                       (bac ? (id == 0x66 || id == 0x67 || id == 0x68) : id == 0x65));
                const auto &original = points.at(id);
                assert(payload.size() == original.size() && !memcmp(original.data(), payload.data(), 4));
                if (!ids.empty()) ids += ",";
                ids += std::to_string(id);
                if (fault != '!') points[id] = payload;
                if (!fault) frame(7, payload);
                break;
            }
            default:
                assert(false);
            }
            pos = end + 1;
        }
        return ids;
    }

    Panel(bool fanCoil, int factor, bool floor, bool invalidModel) : bac(fanCoil), scale(factor) {
        network.firstDevice = &device;
        device.setMqttSendChangedValues(true);
        assert(!device.isDeviceStateComplete());
        points[1] = {1, 1, 0, 1, 1};
        points[2] = value(2, 22);
        points[3] = value(3, 21);
        points[4] = {4, 4, 0, 1, 1};
        points[5] = {5, 1, 0, 1, 0};
        points[6] = {6, 1, 0, 1, 0};
        if (bac) {
            points[0x66] = {0x66, 4, 0, 1, 1};
            points[0x67] = {0x67, 4, 0, 1, 3};
        } else if (floor)
            points[0x66] = value(0x66, 24);
        byte dp = bac ? 0x68 : 0x65;
        points[dp] = {dp, 0, 0, 54};
        for (int i = 0; i < 18; ++i)
            points[dp].insert(points[dp].end(), {0, byte((i % 6) * 4), byte(22 * factor)});
        for (int i = 0; i < 6; ++i) {
            tick();
            assert(deliver().empty());
        }
        if (invalidModel) {
            assert(!device.acceptsCommands() && !device.isDeviceStateComplete());
            std::string topic = std::string(network.getMqttTopic()) + "/cmnd/things/thermostat/properties/mode";
            char off[] = "off";
            network.mqttCallback(topic.data(), off, 3);
            assert(Serial.output.empty() && EEPROM.commits == 0);
            WStringStream html(8192);
            WCheckedPrint page(&html);
            device.printHomeControls(&page);
            assert(page.ok() && strstr(html.c_str(), "/thermostat") && !strstr(html.c_str(), "/save_control"));
            html.flush();
            device.printConfigPage(nullptr, &page);
            assert(page.ok() && strstr(html.c_str(), "Select the correct model"));
            return;
        }
        assert(device.isDeviceStateComplete());
        network.handleDeviceStateChange(&device);
        emit("");
    }
    void emit(const std::string &ids) {
        std::cout << ids << "\t" << network.messages.at(base + "properties") << std::endl;
        network.messages.clear();
    }
    void command(std::string field, std::string body) {
        if (field == "@counter-step" || field == "@counter-wait" || field == "@counter-silence") {
            const bool silent = field == "@counter-silence";
            if (silent) {
                frame(7, points.at(3));
                tick();
                assert(Serial.output.empty());
                testMillis += 59000;
            }
            wCounter.begin(24576);
            const auto prior = wMillis();
            const int32_t shift = std::stoi(body);
            testMillis += static_cast<unsigned long>(shift);
            if (field == "@counter-wait") {
                // The network wait hook can see a fresh DP before the next loop.
                ++testMillis;
                testRtc += 167;
                frame(7, points.at(3));
                device.serviceSerial(wMillis());
                assert(device.isDeviceStateComplete());
            }
            relay = !relay;
            tick();
            assert(wMillis() - prior == (field == "@counter-wait" ? 51U : 50U));
            const auto topic = std::string(network.getMqttTopic()) + "/tele/mcu";
            assert(device.isDeviceStateComplete() && network.messages[topic] != "Offline");
            if (silent) {
                // Discard the heartbeat. A step at 59 s cannot renew the 60 s lease.
                assert(Serial.output.size() == 7 && Serial.output[3] == 0);
                Serial.output.clear();
                tick(1001);
                assert(!device.isDeviceStateComplete() && network.messages.at(topic) == "Offline");
                for (int i = 0; i < 6 && !device.isDeviceStateComplete(); ++i) {
                    assert(deliver().empty());
                    tick();
                }
                assert(device.isDeviceStateComplete());
            }
            assert(Serial.output.empty());
            refresh();
            emit("");
            return;
        }
        if (field == "@report") {
            // Replay decoded 0x07 units on an initialized panel. The separate
            // byte-stream test checks framing and synchronization on startup.
            Bytes data;
            assert(!bac && body.size() % 2 == 0);
            for (size_t i = 0; i < body.size(); i += 2)
                data.push_back(byte(std::stoul(body.substr(i, 2), nullptr, 16)));
            frame(7, data);
            tick(1);
            assert(device.isDeviceStateComplete() && deliver().empty());
            network.handleDeviceStateChange(&device);
            if (data.at(0) == 0x67 || data.at(0) == 0x68) {
                // BHT reports these two flags only on Info, never as controls.
                auto *out = network.getMQTTResponseStream();
                WCheckedPrint page(out);
                network.firstDevice->printInfoPage(&page);
                const std::string key = data[0] == 0x67 ? "(0x67)" : "(0x68)";
                assert(page.ok() && std::string(out->c_str()).find(
                    key + ":</th><td>" + std::to_string(data.at(4)) + "</td>") != std::string::npos);
            }
            emit("");
            return;
        }
        if (field == "@read-program") {
            assert(device.sendSchedulesToMqtt());
            std::cout << "\t" << network.messages.at(base + "schedules") << std::endl;
            network.messages.clear();
            return;
        }
        if (field == "@restart") {
            const byte dp = bac ? 0x68 : 0x65;
            const Bytes program = points.at(dp);
            if (body == "late") points.erase(dp);
            frame(0, {0});
            tick();
            assert(!device.isDeviceStateComplete());
            for (int i = 0; i < 6 && !device.isDeviceStateComplete(); ++i) {
                assert(deliver().empty()); // Handshake and queries only, no writes.
                tick();
            }
            assert(device.isDeviceStateComplete() && deliver().empty());
            refresh();
            emit("");
            points[dp] = program;
            return;
        }
        if (field == "@program") {
            frame(7, points.at(bac ? 0x68 : 0x65));
            tick();
            assert(device.isDeviceStateComplete() && deliver().empty());
            refresh();
            emit("");
            return;
        }
        if (field == "@pin" || field == "@heat-offline" || field == "@sensor") {
            const bool offline = field == "@heat-offline";
            if (offline) network.mqtt = false;
            if (field != "@sensor") relay = body == "1";
            else if (body == "missing")
                frame(7, {3, 2, 0, 4, 0, 0, 0, 138, 0x66, 2, 0, 4, 0, 0, 0, 242});
            else report();
            tick();
            if (offline) {
                // Reading mode during JSON serialization can hide stale action.
                // Inspect the stored value before any such getter runs.
                assert(device.getPropertyById("action")->equalsString(relay ? "heating" : "idle"));
                network.mqtt = true;
            }
            refresh();
            emit("");
            return;
        }
        // '?' loses only the echo. '!' loses the actual write on the wire.
        char fault = strchr("?!~", field.front()) ? field.front() : 0;
        if (fault) field.erase(0, 1);
        std::string topic = std::string(network.getMqttTopic()) + "/cmnd/things/thermostat/properties";
        bool single = field != "-";
        if (single) topic += "/" + field;
        network.mqttCallback(topic.data(), body.data(), body.size());
        if (!device.isDeviceStateComplete()) {
            refresh();
            assert(!network.messages.count(base + "properties") && !network.messages.count(base + field));
        }
        auto ids = deliver(fault);
        if (fault) {
            assert(!ids.empty());
            tick(1499);
            refresh();
            assert(Serial.output.empty() && !device.isDeviceStateComplete());
            assert(!network.messages.count(base + "properties"));
            if (fault == '~') {
                // Mimic MQTT backpressure during a trace of the readback request.
                // The network wait drains the reply before device.loop returns.
                bool received = false;
                network.logger.setLevelNetwork(LOG_LEVEL_TRACE);
                network.logger.setOnLogCommand([&](int, const char *) {
                    if (received || Serial.output.size() != 7 || Serial.output[3] != 8) return;
                    received = true;
                    assert(deliver().empty());
                    testMillis += 150;
                    device.serviceSerial(testMillis);
                });
                tick(1);
                network.logger.setOnLogCommand(nullptr);
                network.logger.setLevelNetwork(LOG_LEVEL_SILENT);
                assert(received && device.isDeviceStateComplete() && Serial.output.empty());
            } else {
                tick(1);
                assert(Serial.output.size() == 7 && Serial.output[3] == 8);
                assert(deliver().empty());
            }
        }
        tick();
        assert(device.isDeviceStateComplete());
        if (!Serial.output.empty()) {
            assert(deliver().empty());
            tick();
        } // Heartbeat during a long trace.
        refresh();
        if (single) {
            assert(network.messages.count(base + "properties/" + field));
            assert(network.messages.at(base + "properties/" + field) == network.messages.at(base + field));
        }
        emit(ids);
    }
};
int main(int argc, char **argv) {
    int index = argc > 1 ? std::stoi(argv[1]) : 5;
    const byte wire = index >= 48 ? BECABITS1_RELAY_COOL : index >= 24 ? BECABITS1_RELAY_HEAT : 0;
    index %= 24;
    bool bac = index >= 12, floor = !bac && (index & 2);
    int factors[] = {10, 2, 1};
    const int scale = factors[index / 4 % 3];
    // WSettings registers application fields from byte 2 in this isolated app image.
    EEPROM.bytes.fill(0);
    EEPROM.bytes[0] = 0x66;
    EEPROM.bytes[1] = 0xf1;
    EEPROM.bytes[2] = wire | BECABITS1_SWITCHBACKOFF |
                      (floor ? BECABITS1_FLOORSENSOR : 0) |
                      (scale == 1    ? BECABITS1_TEMP_10
                       : scale == 10 ? BECABITS1_TEMP_01
                                     : 0);
    EEPROM.bytes[4] = 1;
    EEPROM.bytes[13] = argc > 2 ? byte(std::stoi(argv[2])) : (bac ? MODEL_BAC_002_ALW : MODEL_BHT_002_GBLW);
    static Panel panel(bac, scale, floor, EEPROM.bytes[13] >= COUNT_DEVICE_MODELS);
    for (std::string field, value; std::cin >> field >> value;)
        panel.command(field, value);
}
