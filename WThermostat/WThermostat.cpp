#include <Arduino.h>

#include "../lib/WAdapter/WAdapter/WNetwork.h"
#ifndef MINIMAL
#include "WBecaDevice.h"
#include "WClock.h"
#include "WMacAlarm.h"
#include "WLogDevice.h"
#include "../lib/WAdapter/WAdapter/WNetworkDevice.h"
#endif
#define APPLICATION "WThermostat"
#ifndef VERSION
#define VERSION "undefined" // gets defined in commandline
#endif

#ifdef MINIMAL
#define FULLVERSION VERSION "-minimal"
#elif DEBUG
#define FULLVERSION VERSION "-debug"
#else
#define FULLVERSION VERSION
#endif

#ifdef DEBUG // use platform.io environment to activate/deactive 
#define SERIALDEBUG true  // enables logging to serial console
#ifdef DEBUG_ESP_PORT
#define DEBUG_MSG(...) DEBUG_ESP_PORT.printf( __VA_ARGS__ )
#else
#define DEBUG_MSG(...)
#endif
#define SERIALSPEED 115200
#else
#define SERIALDEBUG false
#define DEBUG_MSG(...)
#define SERIALSPEED 9600
#endif

const byte FLAG_OPTIONS_APPLICATION = 0xF1;

WNetwork *network;
#ifndef MINIMAL
WNetworkDev *networkDevice;
WLogDevice *logDevice;
WBecaDevice *becaDevice;
WClock *wClock;
#endif

void setup() {
#ifdef MINIMAL
    Serial.begin(SERIALSPEED, SERIAL_8N1, SERIAL_TX_ONLY);
#else
    // Retain a full MCU burst while the network stack is busy.
    Serial.setRxBufferSize(1024);
    Serial.begin(SERIALSPEED);
#endif

    // Wifi and Mqtt connection
    network = new WNetwork(SERIALDEBUG, APPLICATION, FULLVERSION, NO_LED, FLAG_OPTIONS_APPLICATION);
#ifndef MINIMAL
    network->setOnNotify([]() {
        if (network->isSoftAPDesired()){
            becaDevice->reportNetworkToMcu(mcuNetworkMode::MCU_NETWORKMODE_SMARTCONFIG);
        } else if (network->isStation()){
            if (network->isWifiConnected()) {
                becaDevice->reportNetworkToMcu(mcuNetworkMode::MCU_NETWORKMODE_CONNECTEDCLOUD);
                if (network->isMqttConnected()) {
                    becaDevice->refreshMqttState();
                }
            } else {
                becaDevice->reportNetworkToMcu(mcuNetworkMode::MCU_NETWORKMODE_NOTCONNECTED);
            }
        }
        if (networkDevice) networkDevice->updateRssi();
    });
    network->setOnConfigurationFinished([]() {
        // Switch blinking thermostat in normal operating mode back
        network->log()->warning(F("ConfigurationFinished"));
        becaDevice->cancelConfiguration();
    });


    // networkDevice 
    network->log()->trace(F("Loading Network (%d)"), ESP.getMaxFreeBlockSize());
    networkDevice = new WNetworkDev(network, APPLICATION);
    network->addDevice(networkDevice);

    // KaClock - time sync
    network->log()->trace(F("Loading Clock (%d)"), ESP.getMaxFreeBlockSize());
    wClock = new WClock(network, APPLICATION);
    network->addDevice(wClock);
    wClock->setOnTimeUpdate([]() { becaDevice->sendActualTimeToBecaRequested(true); });

    // Communication between ESP and Beca-Mcu
    network->log()->trace(F("Loading BecaDevice (%d)"), ESP.getMaxFreeBlockSize());
    becaDevice = new WBecaDevice(network, wClock);
    network->setOnNetworkWait([]() { becaDevice->serviceSerial(wMillis()); });
    becaDevice->setMqttSendChangedValues(true);
    network->addDevice(becaDevice);

    becaDevice->setOnConfigurationRequest([]() {
        network->startLocalRecovery();
        return true;
    });
    becaDevice->setOnPowerButtonOn([]() {
        // try to go to Station mode if we should be in any other state
        // example: long press power + down for 8 seconds switches to 
        // WiFi reset mode, but blinking mode is not accepted
        network->setDesiredModeStation();
        return true;
    });

    // add MQTTLog
    network->log()->trace(F("Loading LogDevice (%d)"), ESP.getMaxFreeBlockSize());
    logDevice = new WLogDevice(network);
    network->addDevice(logDevice);

    network->migrateRecoverySettings();
    if (network->getSettings()->settingsNeedsUpdate()){
        network->deleteSettingsOld();
        network->log()->trace(F("Writing Config (%d)"), ESP.getMaxFreeBlockSize());
        #ifndef DEBUG
        if (!network->getSettings()->save()) {
            network->getSettings()->writesEnabled = false;
            network->log()->error(F("Settings migration failed; writes disabled until network settings are saved successfully"));
        }
        #else
        network->log()->trace(F("Writing Config - not really, because debug MODE"));
        #endif
    }

    network->setOnMqttHassAutodiscover([](bool removeDiscovery) {
        // https://www.home-assistant.io/integrations/climate.mqtt/
        return becaDevice->sendMqttHassAutodiscover(removeDiscovery);
    });
#endif
    network->log()->trace(F("Starting Webserver (%d)"), ESP.getMaxFreeBlockSize());
    network->startWebServer();

    network->log()->trace(F("Starting initStatic (%d)"), ESP.getMaxFreeBlockSize());
    initStatic();
    network->log()->trace(F("Starting initStatic Done (%d)"), ESP.getMaxFreeBlockSize());
#ifndef MINIMAL
    wCounter.begin(system_rtc_clock_cali_proc());
#endif
}

void loop() {
#if !defined(MINIMAL) && defined(ARDUINO_ARCH_ESP8266) && defined(NONOSDK305)
    // See wDev_MacTim1Arm in NONOS 3.0.5. Skip a split timer read across
    // rollover. Recheck both alarm words before overriding an SDK decision.
    static WMacAlarm watchdogAlarm;
    const volatile uint32_t* timer = reinterpret_cast<const volatile uint32_t*>(0x3ff21048);
    const volatile uint32_t* target = reinterpret_cast<const volatile uint32_t*>(0x3ff210cc);
    const uint32_t hi = timer[1];
    const uint64_t counter = (static_cast<uint64_t>(hi) << 32U) | timer[0];
    const uint32_t upper = target[1];
    const uint64_t alarm = (static_cast<uint64_t>(upper) << 32U) | target[0];
    if (hi == timer[1] && watchdogAlarm.displaced(counter, alarm) && upper == target[1] &&
        static_cast<uint32_t>(alarm) == target[0] && !network->isUpdateRunning()) {
        // restart requires a preceding stop. Keep these SDK calls adjacent.
        system_soft_wdt_stop();
        system_soft_wdt_restart();
    }
#endif
    network->loop(wMillis());
    delay(50);
}
