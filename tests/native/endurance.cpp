// Host-only, accelerated event trace. The test runner inserts the production
// methods below. Only the SDK, broker responses and panel are simulated.
#define TEST_FLASH_SECTORS
#include "EEPROM.h"
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
#include "lib/WAdapter/WAdapter/WJson.h"
#include "lib/WAdapter/WAdapter/WStringStream.h"
#include "lib/WAdapter/WAdapter/WProperty.h"
#include "WThermostat/WMcuWrites.h"

constexpr byte COMMAND_START[] = {0x55,0xaa};
constexpr int WL_CONNECTED = 3, WL_WRONG_PASSWORD = 6, WIFI_STA = 1, WIFI_AP_STA = 3;
constexpr const char* MQTT_STAT = "stat";
unsigned os_random() { return testMillis; }

struct Panel {
    byte receivedCommand[128]{};
    bool receivingDataFromMcu = false, recoveredHeader = false;
    int receiveIndex = -1, commandLength = -1;
    unsigned long lastSerialByte = 0, sampledAt = 0;
    unsigned frames = 0;

    void processSerialCommand(unsigned long) {
        assert(receivedCommand[3] == 0 && commandLength == 1 && receivedCommand[6] == 1);
        ++frames;
    }
    // @serial

    void drain() {
        // During each full DNS or TCP wait, run the line at 9600 8N1 with
        // consecutive heartbeat responses. 800 ms = 96 frames of 8 bytes.
        unsigned long elapsed = millis() - sampledAt;
        assert(elapsed <= 800);
        if (elapsed == 800) {
            assert(!Serial.available());
            Serial.position = 0;
            Serial.input.clear();
            for (int i = 0; i < 96; ++i)
                Serial.input.insert(Serial.input.end(), {0x55,0xaa,1,0,0,1,1,2});
        }
        sampledAt = millis();
        serviceSerial(sampledAt);
    }
};
struct Radio {
    bool dhcp = false, dns = false;
    bool stalled = false, restarting = false;
    unsigned lookups = 0, cycles = 0;
    uint8_t mac[6] = {2,1,2,3,4,5};
    int status() const { return stalled ? WL_WRONG_PASSWORD : dhcp ? WL_CONNECTED : 0; }
    uint32_t localIP() const { return dhcp ? 0x0100000a : 0; }
    const byte* BSSID() const { return mac; }
    void disconnect(){ dhcp = false; }
    void disconnect(bool off, bool erase) {
        assert(off && !erase && stalled && dhcp);
        ++cycles;
        stalled = dhcp = false;
        restarting = true;
    }
    bool mode(int requested) {
        assert(requested == WIFI_STA || requested == WIFI_AP_STA);
        return true;
    }
    int hostByName(const char*, IPAddress&, unsigned timeout) {
        assert(dhcp && timeout == 800);
        ++lookups;
        testMillis += timeout;
        return dns;
    }
} WiFi;
struct Transport : Client {
    unsigned getTimeout() const { return 800; }
    void broker(byte code) {
        sent.clear();
        pos = 0;
        data = {0x20,2,0,code};
        if (!code) data.insert(data.end(), {0x90,3,0,2,0,0x90,3,0,3,0});
    }
} wifiClient;
struct Log {
    template<class... T> void notice(T...) {}
    template<class... T> void warning(T...) {}
};
struct WDevice {
    WProperty* firstProperty = nullptr;
    const char* getId() { return "thermostat"; }
    WDevice* next = nullptr;
    unsigned long lastStateNotify = 0;
};
struct Ip { String toString(){ return "10.0.0.1"; } };

// @constants
struct Network {
    bool isSupportingMqttSingleValues() const { return false; }
    Log log;
    Log* wlog = &log;
    Panel panel;
    WDevice device;
    WDevice* firstDevice = &device;
    WAdapterMqtt client{false, wifiClient, 512};
    WAdapterMqtt* mqttClient = &client;
    WStringStream response{256};
    unsigned apStarts = 0, discoveries = 0;
    bool addressPending = false, restartFlag = false;
    uint32_t stationAddress = 0;
    int lastWifiStatus = -1;
    uint8_t bssid[6] = {2,1,2,3,4,5};
    bool bssidLocked = true, localRecoveryActive = false, recoveryApActive = false, settingsFound = true;
    wnWifiMode wifiModeDesired = WIFIMODE_STATION, wifiModeRunning = WIFIMODE_STATION;
    unsigned long localRecoveryStartedAt = 0, recoveryApStartedAt = 0, apStartedAt = 0;
    unsigned long wifiOfflineSince = 0, gatewayLastSeen = 0, lastMqttConnect = 0, mqttRetryInterval = 0;
    unsigned long lastWifiConnect = 0;
    uint8_t stationAttempts = 0;
    unsigned long hassDiscoveryRequestedAt = 0;
    uint16_t hassDiscoveryDelay = 1000;
    bool hassDiscoveryPending = false, hassStatePending = false;
    std::function<void()> onNetworkWait = [this](){ panel.drain(); };
    std::function<void()> onNotify;
    Network() { client.setIdleCallback(onNetworkWait); }
    bool isSupportingMqtt() const { return true; }
    bool isSupportingMqttHASS() const { return true; }
    bool isSupportingApFallback() const { return false; }
    bool isUpdateRunning() const { return false; }
    bool isStaticIpEnabled() const { return false; }
    bool gatewayReachable(unsigned long) const { return true; }
    bool configureStation() { return true; }
    void connectWifi() {
        // Model a radio that accepts association only after the station was stopped.
        if (WiFi.restarting) {
            WiFi.restarting = false;
            WiFi.dhcp = true;
        }
    }
    void startRecoveryAp(unsigned long now) {
        if (recoveryApActive) return;
        ++apStarts; recoveryApStartedAt = now; recoveryApActive = true;
    }
    void stopRecoveryAp() { recoveryApActive = false; }
    void startMDNS() {}
    bool ensureNetworkStrings() { return true; }
    const char* getSsid() { return "test"; }
    const char* getMqttServer() { return "broker.test"; }
    const char* getMqttPort() { return "1883"; }
    const char* getMqttTopic() { return "fixture"; }
    const char* getMqttUser() { return "test"; }
    const char* getMqttPassword() { return "test"; }
    Ip getDeviceIp() { return {}; }
    String getClientName(bool) { return "soak"; }
    bool sendMqttHassAutodiscover(bool remove) { assert(!remove); ++discoveries; return true; }
    WStringStream* getMQTTResponseStream() { response.flush(); return &response; }

    // @network

    void tick(unsigned long now) {
        panel.sampledAt = testMillis = now;
        enforceBssidLock();
        updateWifiRecovery(now);
        retryStation(now);
        serviceWifiStatus();
        serviceMqtt(now);
    }
    void lost() {
        WiFi.disconnect();
        testCanYield = false;
        mqttWifiLost();
        testCanYield = true;
    }
};

// Reopen just the journal to model a reboot after each failed transaction.
// Keep network counters alive across days to exercise their wrap arithmetic.
static byte testSettings(unsigned day, byte expected) {
    WSettingsFlash store(0);
    store.begin(1024);
    assert(store.length() == 1024 && store.read(123) == expected);
    const auto erases = ESP.erases;
    const byte proposed = expected ^ 1;
    store.write(123, proposed);
    if (day % 17 == 0) {
        ESP.readError = true;
        assert(!store.commit() && ESP.erases == erases);
        ESP.readError = false;
    } else if (day % 7 == 0) {
        ESP.remaining = day * 79 % 5132;
        assert(!store.commit());
        ESP.remaining = -1;
    } else if (day % 31 == 0) {
        assert(store.commit() && ESP.erases == erases + 1);
        expected = proposed;
    } else {
        store.write(123, expected);
        assert(store.commit() && ESP.erases == erases);
    }
    store.end();
    WSettingsFlash reboot(0);
    reboot.begin(1024);
    assert(reboot.length() == 1024 && reboot.read(123) == expected);
    reboot.end();
    return expected;
}

int main() {
    ESP.bytes.fill(0xff);
    byte expected = 0xff;
    wifiClient.connectMs = 800;
    Network n;
    constexpr unsigned days = 3653;
    for (unsigned day = 0; day < days; ++day) {
        const unsigned long t = day * 86400000UL;
        const auto before = wifiClient.connections;
        const auto frames = n.panel.frames;
        n.lost();
        n.tick(t);
        WiFi.mac[5] = 0; WiFi.dhcp = true;
        n.tick(t+10); // same SSID, wrong BSSID
        assert(!WiFi.dhcp && !n.isMqttConnected());
        WiFi.mac[5] = 5;
        n.tick(t+120000);
        assert(n.recoveryApActive && n.apStarts == day+1);
        WiFi.dhcp = true; WiFi.dns = false;
        n.tick(t+130000);
        assert(wifiClient.connections == before && n.panel.frames == frames+96);
        WiFi.dns = true; wifiClient.connectOk = false;
        n.tick(t+160799);
        assert(wifiClient.connections == before);
        n.tick(t+160800);
        assert(wifiClient.connections == before+1 && !n.isMqttConnected());
        wifiClient.connectOk = true;
        wifiClient.broker(day % 2 ? MQTT_CONNECT_BAD_CREDENTIALS : MQTT_CONNECT_UNAUTHORIZED);
        n.tick(t+192400);
        assert(n.mqttLoginRejected() && wifiClient.connections == before+2);
        const auto refusal = millis();
        expected = testSettings(day, expected);

        // A live IP with a failed SDK status must neither strand the device
        // nor cancel the five-minute broker cooldown when the station recovers.
        n.lost();
        WiFi.stalled = WiFi.dhcp = true;
        for (unsigned i = 0; i < 4; ++i) n.tick(refusal + 20000UL*i + 1);
        assert(WiFi.restarting && WiFi.cycles == day+1 && !n.isWifiConnected());
        n.tick(refusal + 60051);
        assert(n.isWifiConnected() && n.mqttLoginRejected() && !n.isMqttConnected());
        for (unsigned i = 0; i < 10; ++i) {
            n.lost(); n.tick(refusal + 100000UL + 20000UL*i + 1);
            WiFi.dhcp = true; n.tick(refusal + 100000UL + 20000UL*(i+1) - 1);
        }
        assert(wifiClient.connections == before+2 && !n.recoveryApActive);
        wifiClient.broker(0);
        n.device.lastStateNotify = 123;
        n.tick(refusal + 300000);
        assert(n.isMqttConnected() && wifiClient.connections == before+3);
        assert(n.panel.frames == frames+7*96 && !Serial.available());
        assert(n.hassDiscoveryPending && !n.device.lastStateNotify);
        n.device.lastStateNotify = millis();
        const auto discovery = millis() + n.hassDiscoveryDelay;
        n.tick(discovery-1);
        assert(n.discoveries == day);
        n.tick(discovery);
        assert(n.discoveries == day+1 && n.hassStatePending && n.device.lastStateNotify);
        n.tick(discovery+1000);
        assert(!n.device.lastStateNotify && !n.hassStatePending);

        // A lost MCU report gets a query, never a repeated write. A late
        // reply resolves it, otherwise restart the handshake at the deadline.
        WMcuWrites pending;
        pending.sent({6,1},millis());
        n.tick(discovery+2500);
        assert(pending.service(millis()) == WMcuWrites::Recovery::Read);
        if (day%2) assert(pending.observe(6,1));
        n.tick(discovery+5500);
        assert(pending.service(millis()) == (day%2 ? WMcuWrites::Recovery::None : WMcuWrites::Recovery::Resync));
        // No PINGRESP. Jump to the next two keepalive deadlines.
        n.tick(discovery+15000);
        n.tick(discovery+30000);
        assert(!n.isMqttConnected());
        wifiClient.broker(0);
        n.tick(t+86399999UL);
        assert(n.isMqttConnected() && n.panel.frames == frames+9*96);
    }
    assert(WiFi.lookups == days*5 && wifiClient.connections == days*4);
    printf("PASS %u days, %u DNS, %u TCP, %u UART frames\n",
           days, WiFi.lookups, wifiClient.connections, n.panel.frames);
}
