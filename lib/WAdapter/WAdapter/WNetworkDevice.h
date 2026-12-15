#ifndef NETWORKDEVICE_H
#define	NETWORKDEVICE_H

#include "Arduino.h"
#include <ESP8266WiFi.h>
#include <EEPROM.h>
#include "WDevice.h"

class WNetworkDev: public WDevice {
public:

    WNetworkDev(WNetwork* network, const String& applicationName) 
            : WDevice(network, "network", "network", DEVICE_TYPE_NETWORK) {
		
        this->providingConfigPage = false;
        this->configNeedsReboot = false;
        this->stateNotifyInterval = 30000;
        this->mainDevice = false;
        this->setMqttRetain(true);
        this->setVisibility(MQTT);


		
        /* properties */
        this->rssi = new WProperty("rssi", "rssi", INTEGER);
        this->rssi->setVisibility(MQTT);
        this->rssi->setReadOnly(true);
        this->rssi->setMqttSendChangedValues(true);
        this->rssi->setOnValueRequest([this](WProperty* p) {updateRssi();});
        this->addProperty(this->rssi);
    
    }

    void toJsonValues(WJson* json, WPropertyVisibility visibility) override {
        WDevice::toJsonValues(json, visibility);
        if (visibility == MQTT) {
            json->propertyString("ip", network->getDeviceIp().toString().c_str());
            json->propertyString("resetReason", ESP.getResetReason().c_str());
            json->propertyUnsignedLong("freeHeap", ESP.getFreeHeap());
        }
    }

    void updateRssi() {
        this->rssi->setInteger(WiFi.RSSI());
    }

private:
    WProperty* rssi;

};


#endif
