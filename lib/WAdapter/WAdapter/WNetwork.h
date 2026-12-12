#ifndef W_NETWORK_H
#define W_NETWORK_H

#define SSE_MAX_QUEUED_MESSAGES 4

#include <optional>
#include <utility>
#include <Arduino.h>
#include <WiFiClient.h>
#include <ESP8266WiFi.h>
#include <lwip/etharp.h>
#include "WebAuthentication.h"
#include <ESPAsyncTCP.h>
#include <ESPAsyncWebServer.h>
#ifdef ESP8266
#include <ESP8266mDNS.h>
#else
#include <ESPmDNS.h>
#endif
#include <WiFiUdp.h>
#include <DNSServer.h>
#include <StreamString.h>
#include "WHtmlPages.h"
#include "web_assets_gz.h"
#ifndef MINIMAL
#include "WAdapterMqtt.h"
#endif
#include "WStringStream.h"
#include "WCheckedPrint.h"
#include "WPageResponse.h"
#include "WDevice.h"
#include "WLed.h"
#include "WSettings.h"
#include "WWifiPassword.h"
#include "WNetworkStrings.h"
#include "WDigestAuth.h"
#include "WJsonParser.h"
#include "WLog.h"
#include "webserverHelper.h"

#define SIZE_MQTT_PACKET 1536
#define SIZE_JSON_PACKET 3096
#define NO_LED (-1)

const char* ID_NETWORK PROGMEM = "network";
const char* NAME_NETWORK PROGMEM = "Network";

const char* CONFIG_PASSWORD PROGMEM = "12345678";
const char* APPLICATION_JSON PROGMEM = "application/json";
const char* CT_TEXT_HTML PROGMEM = "text/html";
const char* CT_TEXT_PLAIN PROGMEM = "text/plain";
const char* CT_TEXT_CSS PROGMEM = "text/css";
const char* CT_TEXT_JS PROGMEM = "text/javascript";
const char* CT_IMAGE_ICON PROGMEM = "image/x-icon";

const char* URI_CONFIG PROGMEM = "/config";
const char* URI_WIFI PROGMEM = "/wifi";
const char* URI_SAVE PROGMEM = "/save_";
const char* URI_INFO PROGMEM = "/info";
const char* URI_RESET PROGMEM = "/reset";
const char* URI_FIRMWARE PROGMEM = "/firmware";
const char* URI_CSS PROGMEM = "/css";
const char* URI_JS PROGMEM = "/js";
const char* URI_FAVICON PROGMEM = "/favicon.ico";

const char* URI_PROPERTIES PROGMEM = "/properties";
const char* URI_THINGS PROGMEM = "/things";

unsigned int httpPort = 80;

const char* STR_HTTP PROGMEM = "http";
const char* STR_TCP PROGMEM = "tcp";
const char* STR_URL PROGMEM = "url";
const char* STR_WEBTHING PROGMEM = "webthing";
const char* STR_TRUE PROGMEM = "true";
const char* STR_FALSE PROGMEM = "false";

const char* PARAM_BODY PROGMEM = "body";

const char* HEADER_CT_ENCODING PROGMEM = "Content-Encoding";
const char* HEADER_CT_ENCODING_GZ PROGMEM = "gzip";

const char* HEADER_CACHECONTROL PROGMEM = "Cache-Control";
const char* HEADER_CACHECONTROL_900 PROGMEM = "max-age=900";

const char* DEFAULT_TOPIC_STATE PROGMEM = "properties";
const char* DEFAULT_TOPIC_SET PROGMEM = "set";

#ifndef MINIMAL
const char* MQTT_CMND PROGMEM = "cmnd";
const char* MQTT_STAT PROGMEM = "stat";
const char* MQTT_TELE PROGMEM = "tele";
#endif

const char* FORM_PW_NOCHANGE PROGMEM = "___NOCHANGE___";

const byte NETBITS1_MQTT       = 1;
const byte NETBITS1_HASS       = 2;
const byte NETBITS1_APFALLBACK = 4;
const byte NETBITS1_MQTTSINGLEVALUES = 8;
const byte NETBITS1_STATIC_IP = 16;
const byte NETBITS1_AUTH_DISABLED = 32;
const byte NETBITS1_RECOVERY_MIGRATED = 64;

const char* PROP_IDX PROGMEM = "idx";
const char* PROP_SSID PROGMEM = "ssid";
const char* PROP_PASSWORD PROGMEM = "password";
const char* PROP_STATICIP PROGMEM = "staticIp";
const char* PROP_SUBNETMASK PROGMEM = "subnetMask";
const char* PROP_GATEWAY PROGMEM = "gateway";
const char* PROP_DNS1 PROGMEM = "dns1";
const char* PROP_DNS2 PROGMEM = "dns2";
const char* PROP_NETBITS1 PROGMEM = "netbits1";
const char* PROP_MQTTSERVER PROGMEM = "mqttServer";
const char* PROP_MQTTPORT PROGMEM = "mqttPort";
const char* PROP_MQTTUSER PROGMEM = "mqttUser";
const char* PROP_MQTTPASSWORD PROGMEM = "mqttPassword";
const char* PROP_MQTTTOPIC PROGMEM = "mqttTopic";
const char* PROP_MQTTSTATETOPIC PROGMEM = "mqttStateTopic";
const char* PROP_MQTTSETTOPIC PROGMEM = "mqttSetTopic";

#ifdef DEBUG
const int maxApRunTimeMinutes = 2;
const int maxConnectFail = 3;
#else
const int maxApRunTimeMinutes = 5;
const int maxConnectFail = 10;
#endif

const unsigned long lockedApRecoveryDelay = 120000UL;

typedef enum wnWifiMode : uint8_t
{
	WIFIMODE_UNSET = 0,
	WIFIMODE_STATION = 1,
	WIFIMODE_AP = 2,
	WIFIMODE_FALLBACK = 3
} wnWifiMode_t;



WiFiEventHandler gotIpEventHandler, disconnectedEventHandler;
WiFiClient wifiClient;
AsyncWebServer *webServer;
WNetwork *wnetwork;
#ifndef MINIMAL
WAdapterMqtt *mqttClient;
#endif

// send() may queue a response until the handler returns. Raw OOM replies are already on the wire.
static bool httpResponseStarted(const AsyncWebServerRequest* request) {
    return request->isSent() || request->getResponse() != nullptr;
}

class WNetwork {
public:
	WNetwork(const WNetwork&) = delete;
	WNetwork& operator=(const WNetwork&) = delete;
	typedef std::function<void(void)> THandlerFunction;
	typedef std::function<bool(void)> THandlerReturnFunction;
	typedef std::function<bool(bool)> THandlerReturnFunctionBool;
	WNetwork(bool debug, const String& applicationName, const String& firmwareVersion,
            int statusLedPin, byte appSettingsFlag)
        : WNetwork(debug, applicationName, firmwareVersion, WStatusLedPin(statusLedPin), appSettingsFlag) {}

    WNetwork(bool debug, const String& applicationName, const String& firmwareVersion,
            WStatusLedPin statusLedPin, byte appSettingsFlag) {

		this->onConfigurationFinished = nullptr;
		this->onNotify = nullptr;
#ifndef MINIMAL
		this->onMqttHassAutodiscover = nullptr;
#endif
		/* https://github.com/esp8266/Arduino/blob/master/doc/esp8266wifi/station-class.rst#reconnect */
		//Serial.printf("AC: %d, ARC: %d\n", WiFi.getAutoConnect(), WiFi.getAutoReconnect());
        WiFi.persistent(false);
        WiFi.setAutoConnect(false);
        WiFi.setAutoReconnect(false);
		WiFi.disconnect();
		WiFi.mode(WiFiMode::WIFI_STA);
		WiFi.encryptionType(wl_enc_type::ENC_TYPE_CCMP);
		WiFi.setOutputPower(20.5);
		WiFi.setPhyMode(WiFiPhyMode::WIFI_PHY_MODE_11N);
		this->applicationName = applicationName;
		this->firmwareVersion = firmwareVersion;
		webServer = nullptr;
		wnetwork=this;
        csrfToken = String(os_random(), HEX) + String(os_random(), HEX);
		this->dnsApServer = nullptr;
		this->debug = debug;
		this->statusLedPin = statusLedPin.value;
		wlog = new WLog((this->debug ? LOG_LEVEL_TRACE : LOG_LEVEL_SILENT), LOG_LEVEL_SILENT, &Serial);
		wlog->setOnLogCommand([this](int level, const char * message) {
			if (this->networkLogActive) return;
			this->networkLogActive=true; /* avoid endless loop */
			WDevice *device = this->firstDevice;
			while (device != nullptr) {
				device->sendLog(level, message);
				device = device->next;
			}
			this->networkLogActive=false;
		});

		this->updateRunning = false;
		this->restartFlag = nullptr;
		this->networkLogActive = false;
		this->connectFailCounter = 0;
		this->apStartedAt = 0;
		this->lastLoopLog = 0;
#ifndef MINIMAL
		this->mqttClient = nullptr;
#endif

		settings = new WSettings(wlog, appSettingsFlag, false);
		if (settings->getNetworkSettingsVersion()!=NETWORKSETTINGS_CURRENT || settings->getApplicationSettingsVersion()!=appSettingsFlag){
			wlog->trace(F("loading oldSettings (network: 0x%02x, app: 0x%02x)"), settings->getNetworkSettingsVersion(), settings->getApplicationSettingsVersion());
			settingsOld = new WSettings(wlog, appSettingsFlag, true);
		} else {
			settingsOld = nullptr;
		}
		settingsFound = loadSettings();
#ifndef MINIMAL
		lastMqttConnect = lastWifiConnect = 0;
#endif
		this->wifiModeDesired = (settingsFound && getSsid() && strlen(getSsid()) ? wnWifiMode::WIFIMODE_STATION : wnWifiMode::WIFIMODE_AP);
		this->wifiModeRunning = wnWifiMode::WIFIMODE_UNSET;
		lastWifiStatus = -1;


		gotIpEventHandler = WiFi.onStationModeGotIP(
				[this](const WiFiEventStationModeGotIP &event) {
					this->logHeap("WiFi Station connected");
					wlog->notice(F("WiFi: Station connected, IP: %s"), this->getDeviceIp().toString().c_str());
					this->connectFailCounter=0;
					startMDNS();
					//Connect, if webThing supported and Wifi is connected as client
					this->notify(true);
				});
		disconnectedEventHandler = WiFi.onStationModeDisconnected(
				[this](const WiFiEventStationModeDisconnected &event) {
					if (!isSoftAP()){
						this->connectFailCounter++;
						wlog->notice(F("WiFi: Station disconnected (count: %u)"), this->connectFailCounter);
#ifndef MINIMAL
						this->mqttWifiLost();
#endif
					}
				});

		
		wlog->notice(F("firmware: %s"), firmwareVersion.c_str());

	}


	//returns true, if no configuration mode and no own ap is opened
	bool loop(unsigned long now) {
		
#ifdef DEBUG
		if (this->lastLoopLog == 0 || now - this->lastLoopLog >= 2000){
			if (WiFi.status() != WL_CONNECTED) wlog->trace(F("WiFi: loop, wifiStatus: %d, modeRunning: %d, modeDesired: %d, now: %d"),
			WiFi.status(), wifiModeRunning, wifiModeDesired, now);
			this->lastLoopLog=now;
		} 
#endif
		bool result = true;
        enforceBssidLock();
        updateWifiRecovery(now);
		if (wifiModeDesired!=wifiModeRunning){
            if (recoveryApActive) stopRecoveryAp();
			if (wifiModeRunning == wnWifiMode::WIFIMODE_FALLBACK || wifiModeRunning == wnWifiMode::WIFIMODE_AP){
				wlog->warning(F("WiFi: deactivating softApMode"));
#ifndef MINIMAL
				this->mqttWifiLost();
#endif
				WiFi.softAPdisconnect();
				lastWifiConnect=0;
				apStartedAt=0;
				deleteDnsApServer();

			}
			if (wifiModeRunning == wnWifiMode::WIFIMODE_STATION){
				WiFi.disconnect();
			}

			if ((wifiModeDesired == wnWifiMode::WIFIMODE_FALLBACK || wifiModeDesired == wnWifiMode::WIFIMODE_AP) &&
                (!configApRetryPending || now - apStartedAt >= 20000UL)) {
				wlog->trace(F("Starting AP Mode"));
				wifiModeRunning = wifiModeDesired;
				// even if currently disconnected - stop trying to connect
				WiFi.disconnect();
				//Create own AP
				this->apStartedAt=now;
				String apSsid = getClientName(false);
				wlog->notice(F("Start AccessPoint for configuration. SSID '%s'"), apSsid.c_str());
                const IPAddress ip(192,168,4,1);
                configApRetryPending = !WiFi.mode(WIFI_AP) || !WiFi.softAPConfig(ip, ip, IPAddress(255,255,255,0)) ||
                    !WiFi.softAP(apSsid.c_str(), CONFIG_PASSWORD);
                if (configApRetryPending) {
                    WiFi.softAPdisconnect(true);
                    wifiModeRunning = wnWifiMode::WIFIMODE_UNSET;
                    wlog->warning(F("WiFi: configuration AP failed, retry in 20 seconds"));
                } else startApDns();
			}


			
			if (wifiModeDesired == wnWifiMode::WIFIMODE_STATION){
				wlog->trace(F("Starting Station Mode"));
				logHeap(PSTR("StationMode"));
				wifiModeRunning = wifiModeDesired;
                configApRetryPending = false;
				lastWifiConnect = 0;
                wifiOfflineSince = gatewayLastSeen = now;
			}
		}
		if (wifiModeRunning == wnWifiMode::WIFIMODE_STATION && 
			WiFi.status() != WL_CONNECTED	&& (lastWifiConnect == 0 || now - lastWifiConnect > 20UL * 1000)){
			logHeap(PSTR("BeforeWifiConnect"));
			wlog->notice(F("WiFi: Connecting to '%s', using Hostname '%s'"), getSsid(), getHostName().c_str());

			WiFi.mode(recoveryApActive ? WIFI_AP_STA : WIFI_STA);

            if (isStaticIpEnabled())
            {
                wlog->notice(F("WiFi: Static IP is configured with IP '%s', gateway '%s', subnet mask '%s', DNS1 '%s', DNS2 '%s'"), 
                            getStaticIp(), getGateway(), getSubnetMask(), getDns1(), getDns2());
                
                IPAddress staticIp, gateway, subnetMask, dns1, dns2;
                bool valuesAreValid = true;

                valuesAreValid &= parseIpv4(getStaticIp(), staticIp);
                valuesAreValid &= parseIpv4(getGateway(), gateway);
                valuesAreValid &= parseIpv4(getSubnetMask(), subnetMask);
                bool dns1IsValid = parseIpv4(getDns1(), dns1);
                bool dns2IsValid = parseIpv4(getDns2(), dns2);

                if (valuesAreValid)
                {
                    if (dns1IsValid)
                    {
                        if (dns2IsValid)
                            WiFi.config(staticIp, gateway, subnetMask, dns1, dns2);
                        else
                            WiFi.config(staticIp, gateway, subnetMask, dns1);                        
                    }
                    else
                    {
                        WiFi.config(staticIp, gateway, subnetMask);
                    }
                } else {
                    WiFi.config(0U, 0U, 0U);
                }
            }
            else
            {
                // Reset it to DHCP
                WiFi.config(0U, 0U, 0U);
            }

			connectWifi();
			logHeap(PSTR("Wifi.begin"));
			apStartedAt=0;
			lastWifiConnect = now;
		}



		if (isWebServerRunning()){
			if ((isSoftAP() || recoveryApActive) && dnsApServer) {
				dnsApServer->processNextRequest();
			}
			result = ((!isSoftAP()) && (!isUpdateRunning()));
		}
#ifndef MINIMAL
        serviceNetworkSave();
        serviceMqtt(now);
#endif

		//Loop led
		if (statusLed != nullptr) {
			statusLed->loop(now);
		}
		//Loop Devices
		WDevice *device = firstDevice;
		while (device != nullptr) {
			device->loop(millis());
#ifndef MINIMAL
			now = millis();
			if ((this->isMqttConnected()) && (this->isSupportingMqtt())
                    && (!device->stateRetryPending || now - device->lastStateFailure >= 1000UL)
					&& ((device->lastStateNotify == 0)
							|| ((device->stateNotifyInterval > 0) &&
								(now - device->lastStateNotify > device->stateNotifyInterval)))
					&& (device->isDeviceStateComplete())) {
				wlog->notice(F("Notify interval is up -> Device state changed..."));
				handleDeviceStateChange(device);
			}
#endif
			device = device->next;
		}
#ifndef MINIMAL
		//WebThingAdapter
		if ((!isUpdateRunning()) && (this->isSupportingWebThing()) && (isWifiConnected())) {
			MDNS.update();
		}

		// process changed properties and send to MQTT
		handleDevicesChangedPropertiesMQTT();
#endif

		//Restart required?
		if (restartFlag!=nullptr) {
			wlog->notice(F("Restart flag: '%s'"), restartFlag);
			this->updateRunning = false;
			delay(1000);
			stopWebServer();
			delay(1000);
			ESP.restart();
			delay(2000);
		}

		if (WiFi.status() != lastWifiStatus){
			wlog->notice(F("WiFi: Status changed from %d to %d"), lastWifiStatus, WiFi.status());
			this->logHeap("WiFi Status");
			lastWifiStatus = WiFi.status(); 
			this->notify( (WiFi.status() == wl_status_t::WL_CONNECTED) );
		}
		return result;
	}

	~WNetwork() {
		delete wlog;
	}

	WSettings* getSettings() {
		return this->settings;
	}
	WSettings* getSettingsOld() {
		return this->settingsOld;
	}
	void deleteSettingsOld(){
		if (this->settingsOld) delete this->settingsOld;
		this->settingsOld=nullptr;
	}

	void setOnNotify(THandlerFunction onNotify) {
		this->onNotify = std::move(onNotify);
	}

	void setOnConfigurationFinished(THandlerFunction onConfigurationFinished) {
		this->onConfigurationFinished = std::move(onConfigurationFinished);
	}

#ifndef MINIMAL
	bool sendMqttHassAutodiscover(bool removeDiscovery){
		if (isSupportingMqtt() && isSupportingMqttHASS() && isMqttConnected() && isStation() && onMqttHassAutodiscover){
			return onMqttHassAutodiscover(removeDiscovery);
		}
		return true;
	}

    void requestHassDiscovery() {
        if (!isSupportingMqttHASS() || hassDiscoveryPending) return;
        hassDiscoveryDelay = 1000 + os_random() % 2001;
        hassDiscoveryPending = true;
        hassStatePending = false;
        hassDiscoveryRequestedAt = millis();
    }

    void serviceHassDiscovery(unsigned long now) {
        if ((!hassDiscoveryPending && !hassStatePending) || !isSupportingMqttHASS() || !isMqttConnected()) return;
        if (now - hassDiscoveryRequestedAt < hassDiscoveryDelay) return;
        if (hassDiscoveryPending) {
            if (sendMqttHassAutodiscover(false)) {
                hassDiscoveryPending = false;
                hassStatePending = true;
                hassDiscoveryDelay = 1000;
            } else {
                hassDiscoveryDelay = hassDiscoveryDelay < 15000 ? 2 * hassDiscoveryDelay : 30000;
            }
            // Start the subscription grace period after the last write. A
            // congested TCP socket can take longer than the delay itself.
            hassDiscoveryRequestedAt = millis();
        } else if (hassStatePending) {
            // Give HA time to subscribe; the device loop sends only complete states.
            for (WDevice* device = firstDevice; device != nullptr; device = device->next)
                device->lastStateNotify = 0;
            hassStatePending = false;
        }
    }

	void setOnMqttHassAutodiscover(THandlerReturnFunctionBool onMqttHassAutodiscover) {
		this->onMqttHassAutodiscover = std::move(onMqttHassAutodiscover);
	}

	bool publishMqtt(const char* topic, const char * message, bool retained=false) {
        if (mqttClient && mqttClient->isPacketBusy()) return false;
		wlog->verbose(F("MQTT... '%s'"), topic);
		wlog->verbose(F("MQTT  .. '%s'"), message);
		if (isMqttConnected()) {
			wlog->verbose(F("MQTT connected... "));
			if (mqttClient->publish(topic, message, retained)) {
				wlog->verbose(F("MQTT sent. Topic: '%s'"), topic);
				return true;
			} else {
				wlog->verbose(F("Sending MQTT message failed, rc=%d"), mqttClient->state());
				this->disconnectMqtt();
				return false;
			}
		} else {
			wlog->notice(F("MQTT not connected..."));
			if (strcmp(getMqttServer(), "") != 0) {
				wlog->verbose(F("Can't send MQTT. Not connected to server: %s"), getMqttServer());
			}
			return false;
		}
		wlog->warning(F("publish MQTT mystery... "));
	}

	bool publishMqtt(const char* topic, WStringStream* response, bool retained=false) {
		return !response->overflowed() && publishMqtt(topic, response->c_str(), retained);
	}

	bool publishMqtt(const char* topic, const char* key, const char* value, const char* key2=nullptr, const char* value2=nullptr, bool retained=false) {
        return publishMqtt(WMqttTopic(topic), key, value, WJsonName(key2), value2, retained);
    }

    bool publishMqtt(WMqttTopic topic, const char* key, const char* value, WJsonName key2=WJsonName(nullptr), const char* value2=nullptr, bool retained=false) {
		if (this->isSupportingMqtt()) {
			WStringStream* response = getMQTTResponseStream();
			WJson json(response);
			json.beginObject();
			json.propertyString(key, value);
			if (key2.value!=nullptr && value2!=nullptr){
				json.propertyString(key2.value, value2);
			}
			json.endObject();
			return publishMqtt(topic.value, response, retained);
		} else {
			return false;
		}
	}
#endif

	// Creates a web server
	void startWebServer() {
		wlog->trace(F("Starting Webserver"));
#ifndef MINIMAL
		if (this->isSupportingMqtt()) {
			this->mqttClient = new WAdapterMqtt(debug, wifiClient, SIZE_JSON_PACKET);
            wifiClient.setTimeout(1000);
            mqttClient->setIdleCallback([this]() { if (onNetworkWait) onNetworkWait(); });
			mqttClient->setCallback(std::bind(&WNetwork::mqttCallback, this,
										std::placeholders::_1, std::placeholders::_2,
										std::placeholders::_3));
		}
#endif		
		if (this->statusLedPin != NO_LED) {
			statusLed = new WLed(statusLedPin);
			statusLed->setOn(true, 500);
		}


		wlog->notice(F("webServer prepared."));

		this->notify(false);
		return;
	}

	void startMDNS(){
		#ifndef MINIMAL
				//WebThings
				if (this->isSupportingWebThing()) {
					//Make the thing discoverable
					//String mdnsName = getHostName() + ".local";
					String mdnsName = this->getDeviceIp().toString();
					wlog->notice(F("MDNS init, name: %s"), mdnsName.c_str());
					logHeap(PSTR("MDNS Init"));
					MDNS.end();
					if (MDNS.begin(mdnsName)) {
						wlog->notice(F("MDNS OK"));
						logHeap(PSTR("MDNS OK"));
						MDNS.addService(STR_HTTP, STR_TCP, httpPort);
						MDNS.addServiceTxt(STR_HTTP, STR_TCP, STR_URL, (String)STR_HTTP + "://" + mdnsName + (String)URI_THINGS);
						MDNS.addServiceTxt(STR_HTTP, STR_TCP, STR_WEBTHING, STR_TRUE);
						wlog->notice(F("MDNS responder started at %s"), mdnsName.c_str());
					}
				}
		#endif
	}

	void stopWebServer() {
		if (this->updateRunning) return;
		if (isWebServerRunning()) {
			initWebserverDeinitHooks(webServer);
			delay(100);
			wlog->notice(F("stopWebServer"));
			webServer->end();
			this->notify(false);
		}
		deleteDnsApServer();
#ifndef MINIMAL
		disconnectMqtt();
#endif
		if (onConfigurationFinished) {
			onConfigurationFinished();
		}
	}

	bool isWebServerRunning() {
		return (webServer != nullptr);
	}

	bool isUpdateRunning() {
		return this->updateRunning;
	}

	bool isDebug() {
		return this->debug;
	}

	bool isSoftAP() {
		return (wifiModeRunning == wnWifiMode::WIFIMODE_AP || wifiModeRunning == wnWifiMode::WIFIMODE_FALLBACK);
	}

	bool isSoftAPDesired() {
		return (wifiModeDesired == wnWifiMode::WIFIMODE_AP || wifiModeDesired == wnWifiMode::WIFIMODE_FALLBACK);
	}

	bool isStation() {
		return (wifiModeRunning == wnWifiMode::WIFIMODE_STATION);
	}

	bool isWifiConnected() {
		return ((!isSoftAP()) && (!isUpdateRunning())
				&& (WiFi.status() == WL_CONNECTED));
	}

#ifndef MINIMAL
	bool isMqttConnected() {
		return ((this->isSupportingMqtt()) && (this->mqttClient != nullptr)
				&& (this->mqttClient->connected()));
	}

    bool mqttLoginRejected() const {
        if (!mqttClient) return false;
        const int reason = mqttClient->state();
        return reason == MQTT_CONNECT_BAD_CREDENTIALS || reason == MQTT_CONNECT_UNAUTHORIZED;
    }

    void mqttWifiLost() {
        // A Wi-Fi transition does not repair credentials or cancel the broker retry delay.
        if (mqttLoginRejected()) return;
        disconnectMqtt();
        mqttRetryInterval = 0;
    }

	void disconnectMqtt() {
		if (this->mqttClient != nullptr) {
			// Closing TCP leaves the retained Offline will to the broker, including
            // after a short write where another MQTT frame cannot safely be sent.
            this->mqttClient->abort();
		}
	}
#endif

	void deleteDnsApServer(){
		if (this->dnsApServer){
			this->dnsApServer->stop();
			delete dnsApServer;
			this->dnsApServer = nullptr;
		}
	}

	IPAddress getDeviceIp() {
		return (isSoftAP() ? WiFi.softAPIP() : WiFi.localIP());
	}

	bool isSupportingWebThing() {
		return true;
	}

	bool isStaticIpEnabled() {
		return (activeNetworkFlags & NETBITS1_STATIC_IP) != 0;
	}

	bool isSupportingMqtt() {
		return (activeNetworkFlags & NETBITS1_MQTT) != 0;
	}

	bool isSupportingMqttHASS() {
		return (activeNetworkFlags & NETBITS1_HASS) != 0;
	}

	bool isSupportingApFallback() {
		return (activeNetworkFlags & NETBITS1_APFALLBACK) != 0;
	}

    bool isAuthenticationRequired() {
        const char* password = getPassword();
        return !password || (*password && (settings->getByte(PROP_NETBITS1) & NETBITS1_AUTH_DISABLED) == 0);
    }

	bool isSupportingMqttSingleValues() {
		return (activeNetworkFlags & NETBITS1_MQTTSINGLEVALUES) != 0;
	}

	const char* getIdx() {
		return networkStrings.get(0, this->idx->c_str());
	}

	const char* getSsid() {
		return this->ssid->c_str();
	}

    void migrateRecoverySettings() {
        const unsigned flags = settings->getByte(PROP_NETBITS1);
        if (!(flags & NETBITS1_RECOVERY_MIGRATED)) {
            unsigned migrated = flags | NETBITS1_RECOVERY_MIGRATED | NETBITS1_APFALLBACK;
            // A long password always has a nonempty legacy prefix, even when its full copy is unavailable.
            if (!*settings->getString(PROP_PASSWORD)) migrated |= NETBITS1_AUTH_DISABLED;
            settings->setByte(PROP_NETBITS1, static_cast<byte>(migrated));
            activeNetworkFlags |= NETBITS1_APFALLBACK;
        }
    }

    void startLocalRecovery() {
        localRecoveryActive = true;
        localRecoveryStartedAt = millis();
        wifiModeDesired = wnWifiMode::WIFIMODE_AP;
    }

    bool isLocalRecoveryRequest(AsyncWebServerRequest* request) {
        return localRecoveryActive && isSoftAP() &&
            (millis() - localRecoveryStartedAt < 300000UL || (isUpdateRunning() && request == updateRequest)) &&
            request->client() && request->client()->localIP() == WiFi.softAPIP();
    }

    bool gatewayReachable(unsigned long now) {
        if (now - gatewayLastCheck < 5000UL) return now - gatewayLastSeen < lockedApRecoveryDelay;
        gatewayLastCheck = now;
        bool reachable = false;
        for (netif* interface = netif_list; interface; interface = interface->next) {
            if (ip4_addr_get_u32(netif_ip4_addr(interface)) != static_cast<uint32_t>(WiFi.localIP())) continue;
            const ip4_addr_t* gateway = netif_ip4_gw(interface);
            struct eth_addr* mac = nullptr;
            const ip4_addr_t* cached = nullptr;
            reachable = !ip4_addr_isany_val(*gateway) &&
                etharp_find_addr(interface, gateway, &mac, &cached) >= 0;
            if (!ip4_addr_isany_val(*gateway)) etharp_request(interface, gateway);
            break;
        }
        if (reachable) gatewayLastSeen = now;
        return now - gatewayLastSeen < lockedApRecoveryDelay;
    }

    void stopRecoveryAp() {
        WiFi.softAPdisconnect(true);
        deleteDnsApServer();
        recoveryApActive = false;
    }

    void startApDns() {
        if (dnsApServer) return;
        dnsApServer = new (std::nothrow) DNSServer();
        if (dnsApServer) {
            dnsApServer->setErrorReplyCode(DNSReplyCode::NoError);
            if (dnsApServer->start(53, "*", WiFi.softAPIP())) return;
            deleteDnsApServer();
        }
        wlog->warning(F("WiFi: AP DNS unavailable; connect to its IP address"));
    }

    void startRecoveryAp(unsigned long now) {
        if (recoveryApActive) return;
        IPAddress apIp(192,168,4,1);
        IPAddress stationAddress = WiFi.localIP(), stationSubnet = WiFi.subnetMask();
        if (isStaticIpEnabled()) {
            IPAddress configuredAddress, configuredSubnet;
            if (parseIpv4(getStaticIp(), configuredAddress) && parseIpv4(getSubnetMask(), configuredSubnet)) {
                stationAddress = configuredAddress;
                stationSubnet = configuredSubnet;
            }
        }
        const uint32_t stationIp = stationAddress, stationMask = stationSubnet;
        const uint32_t apMask = IPAddress(255,255,255,0);
        for (const IPAddress& candidate : {IPAddress(192,168,4,1), IPAddress(172,31,255,1), IPAddress(10,255,255,1)}) {
            const uint32_t address = candidate;
            if ((address & stationMask) != (stationIp & stationMask) &&
                (address & apMask) != (stationIp & apMask)) { apIp = candidate; break; }
        }
        if (!WiFi.mode(WIFI_AP_STA) || !WiFi.softAPConfig(apIp, apIp, IPAddress(255,255,255,0)) ||
            !WiFi.softAP(getClientName(false).c_str(), CONFIG_PASSWORD)) {
            wlog->warning(F("WiFi: recovery AP could not start"));
            WiFi.softAPdisconnect(true);
            wifiOfflineSince = gatewayLastSeen = now;
            return;
        }
        startApDns();
        recoveryApActive = true;
        recoveryApStartedAt = now;
        wlog->warning(F("WiFi: recovery AP started; station connection remains enabled"));
    }

    void updateWifiRecovery(unsigned long now) {
        if (localRecoveryActive && now - localRecoveryStartedAt >= 300000UL && !isUpdateRunning()) {
            localRecoveryActive = false;
            if (strlen(getSsid())) wifiModeDesired = wnWifiMode::WIFIMODE_STATION;
        }
        if (wifiModeRunning == wnWifiMode::WIFIMODE_STATION && wifiModeDesired == wnWifiMode::WIFIMODE_STATION) {
#ifdef MINIMAL
            const bool fallbackEnabled = true;
#else
            const bool fallbackEnabled = isSupportingApFallback();
#endif
            const bool connected = WiFi.status() == WL_CONNECTED;
            if (connected) wifiOfflineSince = now;
            else gatewayLastSeen = now;
            const bool staticFault = connected && isStaticIpEnabled() && fallbackEnabled && !gatewayReachable(now);
            const bool offline = !connected && (fallbackEnabled || bssidLocked) && now - wifiOfflineSince >= lockedApRecoveryDelay;
            if (!isUpdateRunning()) {
                if (recoveryApActive && now - recoveryApStartedAt >= maxApRunTimeMinutes * 60UL * 1000) {
                    stopRecoveryAp();
                    wifiOfflineSince = gatewayLastSeen = now;
                } else if (staticFault || offline) startRecoveryAp(now);
            }
        }
        if (wifiModeRunning == wnWifiMode::WIFIMODE_FALLBACK && !isUpdateRunning() && settingsFound &&
            now - apStartedAt > maxApRunTimeMinutes * 60UL * 1000) {
            connectFailCounter = 0;
            wifiModeDesired = wnWifiMode::WIFIMODE_STATION;
        }
    }

    String getBssid() const {
        if (!bssidLocked) return "";
        char value[18];
        snprintf(value, sizeof(value), "%02X:%02X:%02X:%02X:%02X:%02X",
                 bssid[0], bssid[1], bssid[2], bssid[3], bssid[4], bssid[5]);
        return String(value);
    }

    static bool parseBssid(const String& value, uint8_t* address) {
        if (!address || value.length() != 17) return false;
        uint8_t parsed[6];
        for (unsigned i = 0; i < 6; ++i) {
            const unsigned pos = i * 3;
            if (!isxdigit(static_cast<unsigned char>(value[pos])) ||
                !isxdigit(static_cast<unsigned char>(value[pos + 1])) ||
                (i < 5 && value[pos + 2] != ':')) return false;
            const char octet[] = {value[pos], value[pos + 1], '\0'};
            parsed[i] = static_cast<uint8_t>(strtoul(octet, nullptr, 16));
        }
        if ((parsed[0] & 1U) || !(static_cast<unsigned>(parsed[0]) | parsed[1] | parsed[2] | parsed[3] | parsed[4] | parsed[5])) return false;
        memcpy(address, parsed, sizeof(parsed));
        return true;
    }

    void enforceBssidLock() {
        if (!bssidLocked || isUpdateRunning() || WiFi.status() != WL_CONNECTED) return;
        const uint8_t* connected = WiFi.BSSID();
        if (!connected || memcmp(connected, bssid, sizeof(bssid)) != 0) WiFi.disconnect();
    }

    void connectWifi() {
        if (bssidLocked) {
            uint8_t address[6];
            if (!parseBssid(getBssid(), address)) return;
        }
        const char* password = getPassword();
        if (!password || !ensureNetworkStrings()) return;
        WiFi.hostname(getHostName());
        WiFi.begin(getSsid(), password, 0, bssidLocked ? bssid : nullptr);
        WiFi.setAutoReconnect(true);
    }

    void loadBssid() {
        // Keep all legacy network/application offsets, including minimal firmware, unchanged.
        settingsFlash.begin(EEPROM_SIZE);
        bssidLocked = settingsFlash.read(LEGACY_EEPROM_SIZE - 8) == 0xB5;
        for (int i = 0; i < 6; ++i) bssid[i] = settingsFlash.read(LEGACY_EEPROM_SIZE - 7 + i);
        settingsFlash.end();
    }

    bool saveBssid(const uint8_t* address, bool locked, bool staged = false) {
        if (!staged) settingsFlash.begin(EEPROM_SIZE);
        settingsFlash.write(LEGACY_EEPROM_SIZE - 8, locked ? 0xB5 : 0xFF);
        for (int i = 0; i < 6; ++i) settingsFlash.write(LEGACY_EEPROM_SIZE - 7 + i, address[i]);
        const bool saved = staged || settingsFlash.commit();
        if (!staged) {
            if (!saved) settingsFlash.begin(EEPROM_SIZE);
            settingsFlash.end();
        }
        return saved;
    }

	const char* getPassword() {
		const char* legacy = settings->getString(PROP_PASSWORD);
        if (!wifiPasswordReady) wifiPasswordReady = WWifiPassword::load(getSsid(), legacy, extendedWifiPassword);
        if (!wifiPasswordReady) return nullptr;
        return extendedWifiPassword.length() ? extendedWifiPassword.c_str() : legacy;
	}

	const char* getStaticIp() {
		return settings->getString(PROP_STATICIP);
	}

	const char* getSubnetMask() {
		return settings->getString(PROP_SUBNETMASK);
	}

	const char* getGateway() {
		return settings->getString(PROP_GATEWAY);
	}
    
	const char* getDns1() {
		return settings->getString(PROP_DNS1);
	}
    
	const char* getDns2() {
		return settings->getString(PROP_DNS2);
	}

	const char* getMqttServer() {
		return settings->getString(PROP_MQTTSERVER);
	}

	const char* getMqttPort() {
		return settings->getString(PROP_MQTTPORT);
	}

    bool ensureNetworkStrings() {
        if (networkStrings.available()) return true;
        if (!networkStrings.canRetry()) return false;
        const char* legacy[] = {idx->c_str(), settings->getString(PROP_MQTTUSER),
            settings->getString(PROP_MQTTPASSWORD), mqttBaseTopic->c_str()};
        return networkStrings.loadAndMigrate(legacy, nullptr);
    }

	const char* getMqttTopic() {
		return networkStrings.get(3, this->mqttBaseTopic->c_str());
	}

	const char* getMqttUser() {
		return networkStrings.get(1, settings->getString(PROP_MQTTUSER));
	}

	const char* getMqttPassword() {
		return networkStrings.get(2, settings->getString(PROP_MQTTPASSWORD));
	}

	void addDevice(WDevice *device) {
		if (statusLed == nullptr) {
			statusLed = device->getStatusLed();
			if (statusLed != nullptr) {
				statusLed->setOn(true, 500);
			}
		}
		if (this->lastDevice == nullptr) {
			this->firstDevice = device;
			this->lastDevice = device;
		} else {
			this->lastDevice->next = device;
			this->lastDevice = device;
		}

	}

	WLog* log() {
		return wlog;
	}

	void logHeap(const char * s){
		this->log()->trace(F("Heap Info %s: MaxFree: %d, Uptime: %d"), s, ESP.getMaxFreeBlockSize(), millis()/1000);
	}
	void logHeap(){
		this->log()->trace(F("Heap Info: MaxFree: %d, Uptime: %d"), ESP.getMaxFreeBlockSize(), millis()/1000);
	}

    template<class Serializer>
    static void sendJson(AsyncWebServerRequest* request, Serializer serialize) {
        AsyncResponseStream* response = request->beginResponseStream(APPLICATION_JSON);
        if (!response) { request->send(503); return; }
        WCheckedPrint output(response);
        WJson json(&output);
        serialize(json);
        if (!output.ok()) { delete response; request->send(503); return; }
        request->send(response);
    }

	WStringStream* getMQTTResponseStream() {
        if (responseStream) responseStream->flush();
        else responseStream.emplace(SIZE_MQTT_PACKET);
        return &*responseStream;
	}

	void setDesiredModeAp(){
		this->wifiModeDesired = wnWifiMode::WIFIMODE_AP;
	}

	void setDesiredModeFallback(){
		this->wifiModeDesired = wnWifiMode::WIFIMODE_FALLBACK;
	}
	void setDesiredModeStation(){
		if (getSsid() && strlen(getSsid()) ) this->wifiModeDesired = wnWifiMode::WIFIMODE_STATION;
	}
	String getMacAddress(){
		return WiFi.macAddress();
	}
	String getApplicationName(){
		return applicationName;
	}

    static void setPageStatus(WCheckedPrint* page, int code) {
        static_cast<WPageResponse*>(page->getTarget())->setCode(code);
    }

    const char* getCsrfToken() const { return csrfToken.c_str(); }

	String getFirmwareVersion(){
		return firmwareVersion;
	}

	void handleUnknown(AsyncWebServerRequest *request) {
		wlog->warning(F("Webserver: 404: '%s'"), request->url().c_str());
		request->send(404, CT_TEXT_PLAIN, F("404: Not found"));
	}

	void initWebserverInitHooks(AsyncWebServer *webServer){
		WDevice *device = this->firstDevice;
		while (device != nullptr) {
			device->bindWebServerCalls(webServer);
			device->webserverInitHook(webServer);
			device = device->next;
		}

	}
	void initWebserverDeinitHooks(AsyncWebServer *webServer){
		WDevice *device = this->firstDevice;
		while (device != nullptr) {
			device->webserverDeinitHook(webServer);
			device = device->next;
		}

	}

    static bool parseIpv4(const char* text, IPAddress& address) {
        if (!text) return false;
        unsigned digits = 0;
        for (const char* p = text; *p; ++p) {
            if (*p == '.') {
                if (!digits) return false;
                digits = 0;
            } else if (*p < '0' || *p > '9' || ++digits > 3) return false;
        }
        return digits && address.fromString(text);
    }

    static bool validStaticNetwork(const String& ipValue, const String& maskValue, const String& gatewayValue) {
        IPAddress ip, mask, gateway;
        if (!parseIpv4(ipValue.c_str(), ip) || !parseIpv4(maskValue.c_str(), mask) || !parseIpv4(gatewayValue.c_str(), gateway)) return false;
        uint32_t address = 0, subnet = 0, router = 0;
        for (int i = 0; i < 4; ++i) {
            address = (address << 8U) | static_cast<uint32_t>(ip[i]);
            subnet = (subnet << 8U) | static_cast<uint32_t>(mask[i]);
            router = (router << 8U) | static_cast<uint32_t>(gateway[i]);
        }
        const uint32_t hostMask = ~subnet;
        return ip[0] > 0 && ip[0] < 224 && ip[0] != 127 && gateway[0] > 0 && gateway[0] < 224 && gateway[0] != 127 &&
            subnet && hostMask >= 3 && !(hostMask & (hostMask + 1)) &&
            (address & subnet) == (router & subnet) && address != router &&
            (address & hostMask) && (address & hostMask) != hostMask &&
            (router & hostMask) && (router & hostMask) != hostMask;
    }

    WDigestAuth digestAuth;

    void requestAdminLogin(AsyncWebServerRequest* request) {
        const String challenge = digestAuth.challenge();
        if (!challenge.length()) { request->send(503); return; }
        AsyncWebServerResponse* response = request->beginResponse(401);
        if (!response) { request->send(503); return; }
        response->addHeader("WWW-Authenticate", challenge);
        request->send(response);
    }

    static void settingsUnavailable(AsyncWebServerRequest* request) {
        request->send_P(503, CT_TEXT_PLAIN, PSTR("Could not read full network settings. Retry or reboot."));
    }

    bool authorize(AsyncWebServerRequest* request, bool mutation = false) {
        if (httpResponseStarted(request)) return false;
        // A second tab must not reboot or change settings during an upload.
        if (mutation && (restartFlag || (isUpdateRunning() && request != updateRequest))) {
            request->send(409);
            return false;
        }
        if (request->hasHeader("Origin")) {
            const String origin = request->getHeader("Origin")->value();
            if (origin != String("http://") + request->host() && origin != String("https://") + request->host()) {
                request->send(403, CT_TEXT_PLAIN, "Cross-origin request rejected");
                return false;
            }
        }
        const char* password = getPassword();
        if (!password) { settingsUnavailable(request); return false; }
        const bool provisioning = isSoftAP() && (strlen(getSsid()) == 0 ||
            (wifiModeRunning == wnWifiMode::WIFIMODE_AP && !*password));
        if (!provisioning && !isLocalRecoveryRequest(request) && isAuthenticationRequired()) {
            if (!digestAuth.authenticate(request, password)) {
                requestAdminLogin(request);
                return false;
            }
        }
        if (mutation && request->method() == HTTP_POST && request->url() != URI_FIRMWARE) {
            if (!request->hasParam("csrf", true) || request->getParam("csrf", true)->value() != csrfToken) {
                request->send(403, CT_TEXT_PLAIN, "Invalid form token; reload the page");
                return false;
            }
        }
        return true;
    }

    void setOnNetworkWait(THandlerFunction callback) { onNetworkWait = std::move(callback); }

    void handlePutBodyDone(AsyncWebServerRequest* request) {
        free(request->_tempObject);
        request->_tempObject = nullptr;
    }

    void handlePutBody(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
        if (httpResponseStarted(request)) return;
        if (!index) {
            if (!authorize(request, true)) return;
            if (!total || total > SIZE_JSON_PACKET) { request->send(413); return; }
            if (request->_tempObject) { request->send(400); return; }
            request->_tempObject = calloc(1, sizeof(HttpBody) + total);
            if (!request->_tempObject) { request->send(503); return; }
            static_cast<HttpBody*>(request->_tempObject)->capacity = total;
            // ESPAsyncWebServer frees _tempObject when a request disconnects.
        }
        HttpBody* body = static_cast<HttpBody*>(request->_tempObject);
        if (!body || total != body->capacity || index != body->received || index > total || len > total - index) {
            request->send(400);
            return;
        }
        memcpy(body->data + index, data, len);
        body->received += len;
        body->data[body->received] = 0;
    }

	void handleOnThings(AsyncWebServerRequest *request){
		if (request->method()!=HTTP_GET && request->method()!=HTTP_PUT){
			request->send(405); // METHOD NOT ALLOWD
			return;
		}
		bool isPut=(request->method()==HTTP_PUT);
        if (isPut && !authorize(request, true)) return;

		String uri = request->url();
        if (uri.endsWith("/")) uri.remove(uri.length() - 1);

		if (!uri.startsWith(URI_THINGS)){
			handleUnknown(request); return;
		}
			
		if (uri.equals(URI_THINGS)){
			if (!isPut) sendDevicesStructure(request);
			else request->send(405);
			return;
		}
		if (!uri.startsWith((String)URI_THINGS + (String)URI_SEP)){
			handleUnknown(request); return;
		}
		String devName=uri.substring(((String)URI_THINGS + (String)URI_SEP).length());
		WDevice *device = this->firstDevice;
		while (device != nullptr) {
			if (devName.startsWith(device->getId())){
				// match
				if (devName.equals(device->getId())){
					if (!isPut) sendDeviceStructure(request, device);
					else request->send(405);
					return;
				} else if (devName.equals((String)device->getId() + URI_PROPERTIES)){
					if (!isPut){
						sendDeviceValues(request, device);
					} else {
						setPropertyValue(request, device);
					}
					return;
				} else if (devName.startsWith((String)device->getId() + URI_PROPERTIES + URI_SEP)){
					String propName=devName.substring(((String)device->getId() + URI_PROPERTIES + URI_SEP).length());
					WProperty * property = device->firstProperty;
					while (property != nullptr) {
						if (property->isVisible(WEBTHING)) {
							if (propName.equals(property->getId())){
								if (!isPut){
									getPropertyValue(request, property);
								} else {
									setPropertyValue(request, device, property);
								}
								return;
							}
						}
						property = property->next;
					}
				}
			}
			device = device->next;
		}

		handleUnknown(request);
		return;
	}

	void replyStaticHeader(AsyncWebServerRequest *request, AsyncWebServerResponse *response, bool gzip){
        if (!response) { request->send(503); return; }
		if (gzip) response->addHeader(HEADER_CT_ENCODING, HEADER_CT_ENCODING_GZ);
		response->addHeader(HEADER_CACHECONTROL, HEADER_CACHECONTROL_900);
		request->send(response);

	}

	void replyStatic(AsyncWebServerRequest *request, const String &contentType, const uint8_t * content, size_t len, bool gzip=false){
		AsyncWebServerResponse *response = request->beginResponse(200, contentType, content, len);
		replyStaticHeader(request, response, gzip);
	}
    void replyStatic(AsyncWebServerRequest *request, const String &contentType, PGM_P content, bool gzip=false) {
        // The pointer-only overload creates a String copy, even for PROGMEM on ESP8266.
        replyStatic(request, contentType, reinterpret_cast<const uint8_t*>(content), strlen_P(content), gzip);
    }

	void handleOnRoot(AsyncWebServerRequest *request){
		String url=request->url();
        const bool mutation = url.startsWith(URI_SAVE) || url == URI_RESET;
        if (mutation && request->method() != HTTP_POST) { request->send(405); return; }
        if (!url.startsWith(URI_THINGS) && !authorize(request, mutation)) return;
		if (!checkAndLogWebAccess(request)) return;
		bool handled=true;
		if (request->method()==HTTP_GET || request->method()==HTTP_POST){
			if (url.equals("") || 
			url.equals(F("/")) || 
			// Android Captive Portal Detection
			url.equals(F("/generate_204")) || 
			// Apple Captive Portal Detection
			url.equals(F("/hotspot-detect.html"))){
				request->redirect(URI_CONFIG);
			} else if (url.equals(URI_CONFIG) || url.equals(((String)URI_CONFIG) + "/")){
				handleHttpRootRequest(request);
			} else if (url.equals(URI_WIFI)){
				handleHttpNetworkConfiguration(request);
			} else if (url.equals((String)URI_SAVE+ID_NETWORK)){
                queueNetworkSave(request);
			} else if (url.equals(URI_INFO)){
				handleHttpInfo(request);
			} else if (url.equals(URI_RESET)){
				handleHttpReset(request);
			} else if (url.equals(URI_FIRMWARE)){
				handleHttpFirmwareUpdate(request);
			} else if (url.equals(URI_CSS)){
				replyStatic(request, CT_TEXT_CSS, PAGE_CSS_GZ, sizeof(PAGE_CSS_GZ), true);
			} else if (url.equals(URI_JS)){
				replyStatic(request, CT_TEXT_JS, PAGE_JS_GZ, sizeof(PAGE_JS_GZ), true);
#ifndef MINIMAL
			} else if (url.equals(F("/save_control"))) {
                for (WDevice* item = firstDevice; item; item = item->next)
                    if (item->submitHomeControl(request)) return;
                request->send(404);
            } else if (url.equals(F("/weblog.js"))) {
                replyStatic(request, CT_TEXT_JS, WEBLOG_JS_GZ, sizeof(WEBLOG_JS_GZ), true);
            } else if (url.equals(F("/home.js"))){
                replyStatic(request, CT_TEXT_JS, HOME_JS_GZ, sizeof(HOME_JS_GZ), true);
            } else if (url.equals(F("/program.js"))){
                replyStatic(request, CT_TEXT_JS, SCHEDULE_JS_GZ, sizeof(SCHEDULE_JS_GZ), true);
			} else if (url.equals(URI_FAVICON)){
				replyStatic(request, CT_IMAGE_ICON, favicon_ico_gz, favicon_ico_gz_len, true);
#endif
			} else if (url.startsWith(URI_THINGS)){
				handleOnThings(request);
			} else {
				handled=false;
				WDevice *device = this->firstDevice;
				while (device != nullptr) {
					String did("/");
					did.concat(device->getId());
					String saveDid(URI_SAVE);
					saveDid.concat(device->getId());
					if (url.equals(did)){
						handleHttpDeviceConfiguration(request, device);
						handled=true;
						break;
					} else if (url.equals(saveDid)){
						handleHttpSaveDeviceConfiguration(request, device);
						handled=true;
						break;
					}
					if (url.startsWith(did) or url.startsWith(saveDid)){
						WPage *subpage = device->firstPage;
						while (subpage != nullptr) {
							String didSub(did);
							didSub.concat("_");
							didSub.concat(subpage->getId());
							String saveDidSub(URI_SAVE);
							saveDidSub.concat(device->getId());
							saveDidSub.concat("_");
							saveDidSub.concat(subpage->getId());
							if (url.equals(didSub)){
								handleHttpDevicePage(request, device, subpage);
								handled=true;
								break;
							}
							if (url.equals(saveDidSub)){
								handleHttpDevicePageSubmitted(request, device, subpage);
								handled=true;
								break;
							}
							subpage = subpage->next;
						}
						if (handled) break; // why has c no break(2)
					}
					device = device->next;
				}

			}
		} else {
			handled=false;
		}
		if (!handled){
			handleUnknown(request);
		}
	}

static uint32_t firmwareUploadCapacity() {
    // getFreeSketchSpace rounds the running image up to a sector and ends at
    // FS_start, our first settings sector. Reject unreadable or corrupt sizes.
    const uint32_t used = ESP.getSketchSize();
    const uint32_t flash = ESP.getFlashChipSize();
    if (!used || used > flash) return 0;
    const uint32_t space = ESP.getFreeSketchSpace();
    return space <= flash - used ? space : 0;
}

void handleHttpFirmwareUpdateProgress(AsyncWebServerRequest* request, const String& filename, size_t index, uint8_t* data, size_t len, bool final) {
    if (!authorize(request, true)) return;
    if (!index) {
        if (updateRunning) { request->send(409); return; }
#ifndef MINIMAL
        // Retiring discovery may yield before a network save schedules reboot.
        if (!pendingNetworkSave.expired()) { request->send(409); return; }
#endif
        const uint32_t freeSpace = firmwareUploadCapacity();
        if (!freeSpace) { request->send(507); return; }
        updateRunning = true;
        updateRequest = request;
        updateReceived = 0;
        updateFileComplete = false;
        firmwareUpdateError = nullptr;
#ifndef MINIMAL
        disconnectMqtt();
#endif
        request->onDisconnect([this, request]() {
            if (updateRequest == request) {
                if (Update.isRunning()) Update.end(false);
                updateRequest = nullptr;
                updateRunning = false;
            }
        });
        Update.runAsync(true);
        if (!Update.begin(freeSpace)) {
            setFirmwareUpdateError("Can't start update: ");
            return;
        }
        // Optional transfer checksum from espupload.py. Browser multipart
        // uploads do not set custom headers.
        const auto* digest = request->getHeader("X-MD5");
        if (digest && !Update.setMD5(digest->value().c_str())) {
            request->send(400);
            return;
        }
    }
    if (updateRequest != request) { request->send(409); return; }
    if (Update.hasError() || !Update.isRunning()) return;
    const size_t capacity = Update.size();
    if (updateFileComplete || index != updateReceived || (len && !data)) { request->send(400); return; }
    if (index > capacity || len > capacity - index) { request->send(413); return; }
    // eboot uses the gzip trailer to choose how many sectors to overwrite.
    // Track ISIZE even when the four little-endian bytes span HTTP chunks.
    if (!index) updateGzip = len && data[0] == 0x1f;
    if (updateGzip) {
        for (size_t i = len > 4 ? len - 4 : 0; i < len; ++i)
            updateExpanded = (updateExpanded >> 8) | (uint32_t(data[i]) << 24);
    }
    updateReceived += len;
    // end(false) can commit a full image. Keep the final byte back until the
    // entire HTTP request succeeds, even when this chunk ends the file.
    if (len && updateReceived == capacity) updateLastByte = data[--len];
    if (len && Update.write(data, len) != len) {
        setFirmwareUpdateError("Can't upload file: ");
        return;
    }
    updateFileComplete = final;
}

void handleHttpFirmwareUpdateFinished(AsyncWebServerRequest* request) {
    const bool authorized = authorize(request, true);
    if (request != updateRequest) {
        if (authorized) request->send(409);
        return;
    }
    bool complete = authorized && updateFileComplete && updateReceived && !firmwareUpdateError &&
        Update.isRunning() && !Update.hasError();
    // First settings sector in pio/wthermostat.flash.1m.ld. The upload
    // capacity above only bounds the compressed file in the staging area.
    if (updateGzip && (updateReceived < 18 || updateExpanded < 4120 || updateExpanded > 0xFA000))
        complete = false;
    if (complete && updateReceived == Update.size()) complete = Update.write(&updateLastByte, 1) == 1;
    if (complete && (!Update.end(true) || Update.hasError())) {
        setFirmwareUpdateError("Can't finish update: ");
        complete = false;
    }
    updateRequest = nullptr;
    updateRunning = false;
    if (!complete) {
        if (Update.isRunning()) Update.end(false);
        if (authorized) request->send(400, CT_TEXT_PLAIN, "Firmware update failed; running firmware preserved");
        return;
    }
    restart(request, F("Update successful."));
}


private:
	WDevice *firstDevice = nullptr;
	WDevice *lastDevice = nullptr;
	WLog* wlog;
	THandlerFunction onNotify;
	THandlerFunction onConfigurationFinished;
	THandlerReturnFunctionBool onMqttHassAutodiscover;
	bool debug, updateRunning;
	const __FlashStringHelper* restartFlag;
	DNSServer *dnsApServer;
	int networkState;
	String applicationName;
	String firmwareVersion;
	const __FlashStringHelper* firmwareUpdateError;
	byte activeNetworkFlags = 0;
	WProperty *mqttBaseTopic;
    WNetworkStrings networkStrings;
    std::optional<WStringStream> responseStream;
    WProperty *staticIp;
    WProperty *subnetMask;
    WProperty *gateway;
    WProperty *dns1;
    WProperty *dns2;
    struct HttpBody {
        size_t capacity;
        size_t received;
        char data[1];
    };
    String csrfToken;
    THandlerFunction onNetworkWait;
    AsyncWebServerRequest* updateRequest = nullptr;
    uint8_t updateLastByte = 0;
    bool updateFileComplete = false;
    bool updateGzip = false;
    uint32_t updateExpanded = 0;
    size_t updateReceived = 0;
#ifndef MINIMAL
    AsyncWebServerRequestPtr pendingNetworkSave;
#endif
#ifndef MINIMAL
	WAdapterMqtt *mqttClient;
	unsigned long lastMqttConnect;
    unsigned long mqttRetryInterval = 0;
    unsigned long hassDiscoveryRequestedAt = 0;
    uint16_t hassDiscoveryDelay = 1000;
    bool hassDiscoveryPending = false;
    bool hassStatePending = false;
#endif
	WProperty *ssid;
	uint8_t bssid[6]{};
	bool bssidLocked = false;
    unsigned long wifiOfflineSince = 0;
    unsigned long gatewayLastCheck = 0, gatewayLastSeen = 0;
    unsigned long recoveryApStartedAt = 0, localRecoveryStartedAt = 0;
    bool recoveryApActive = false, localRecoveryActive = false;
    String extendedWifiPassword;
    bool wifiPasswordReady = false;
	WProperty *idx;
	unsigned long lastWifiConnect;
	WLed *statusLed = nullptr;
	int statusLedPin;
	WSettings *settings;
	WSettings *settingsOld;
	bool settingsFound;
	bool networkLogActive;
	unsigned connectFailCounter;
	unsigned long apStartedAt;
    bool configApRetryPending = false;
	unsigned long lastLoopLog;

	wnWifiMode_t wifiModeDesired;
	wnWifiMode_t wifiModeRunning;
	int lastWifiStatus;

#ifndef MINIMAL
	/*
	 * called by WNetwork.h in notify() after wifi/mqtt connect
	 * and in WNetwork.h loop() after stateNotifyInterval reached (per device)
	 */
	void handleDeviceStateChange(WDevice *device) {
		String topic = String(getMqttTopic()) + "/" + MQTT_STAT + "/things/" + String(device->getId()) + "/properties";
		wlog->notice(F("Device state changed -> send device state... %s"), topic.c_str());
		mqttSendDeviceState(topic, device);
	}

	void mqttSendDeviceState(const String& topic, WDevice *device) {		
		if ((this->isMqttConnected()) && (isSupportingMqtt())){
			if (device->isDeviceStateComplete()) {
				wlog->notice(F("Send actual device state via MQTT %s"), topic.c_str());
				WStringStream* response = getMQTTResponseStream();
				WJson json(response);
				json.beginObject();
				if (device->isMainDevice()) {
					json.propertyString(PROP_IDX, getIdx());
					json.propertyString("ip", getDeviceIp().toString().c_str());
					json.propertyString("firmware", firmwareVersion.c_str());
				}
				device->toJsonValues(&json, MQTT);
				json.endObject();
								
                // TCP writes can yield to an HTTP control. Mark this snapshot
                // before sending so a concurrent change can re-arm delivery.
                device->lastStateNotify = millis();
                if (!device->lastStateNotify) device->lastStateNotify = ULONG_MAX;
				if (response->overflowed() || !publishMqtt(topic.c_str(), response->c_str(), device->isMqttRetain())) {
                    device->lastStateFailure = millis();
                    device->stateRetryPending = true;
					device->lastStateNotify = 0;
					return;
				}
                device->stateRetryPending = false;
				// send single values
				if (isSupportingMqttSingleValues() && device->isVisible(MQTT) and device->isMqttSendChangedValues()) {
					WProperty* property = device->firstProperty;
					while (property != nullptr) {
						if (property->isVisible(MQTT) && !property->isNull()) {
							// we set to Changed, then ne next loop() events the values will be sent out
							property->setChanged();
						}
						property = property->next;
					}
				}
			} else {
				wlog->warning(F("Not sending state via MQTT %s, deviceStateComplete=false"), topic.c_str());
			}
		}
	}

    void mqttCallback(char* ptopic, char* payload, unsigned int length) {
        if (!ptopic || !payload || memchr(payload, 0, length)) return;
        if (!strcmp(ptopic, "homeassistant/status")) {
            if (length == 6 && !memcmp(payload, "online", 6)) requestHassDiscovery();
            return;
        }

        // Resolve the route in the receive buffer. Keep only the suffix and
        // payload across callbacks, since even trace logging can reuse it.
        const char* base = getMqttTopic();
        const size_t baseLength = strlen(base);
        if (!baseLength || strncmp(ptopic, base, baseLength) != 0) return;
        const char* command = ptopic + baseLength;
        const size_t commandLength = strlen(MQTT_CMND);
        if (*command != '/' || strncmp(command + 1, MQTT_CMND, commandLength) != 0) return;
        char* path = ptopic + baseLength + 1 + commandLength;
        constexpr size_t thingsLength = sizeof("/things/") - 1;
        if (strncmp(path, "/things/", thingsLength) != 0) return;
        char* id = path + thingsLength;
        char* separator = strchr(id, '/');
        if (!separator || separator == id) return;
        *separator = 0;
        WDevice* device = getDeviceById(id);
        *separator = '/';
        if (!device) return;

        const String topic(separator + 1), body(payload);
        if (topic.length() != strlen(separator + 1) || body.length() != length) return;
        String reply;
        if (!reply.concat(base) || !reply.concat("/") || !reply.concat(MQTT_STAT) ||
            !reply.concat("/things/") || !reply.concat(device->getId()) || !reply.concat("/")) return;
        wlog->trace(F("Received MQTT callback: '%s'->'%s'"), ptopic, payload);
        if (topic != "properties" && !topic.startsWith("properties/")) {
            device->handleUnknownMqttCallback(reply, topic, body, length);
            return;
        }
        // A trailing slash is optional. Empty payloads are state queries.
        constexpr size_t prefixLength = sizeof("properties/") - 1;
        if (topic.length() <= prefixLength) {
            if (length) {
                WJsonParser parser;
                if (!parser.parse(body.c_str(), device))
                    wlog->warning(F("No properties updated for device %s"), device->getId());
            }
        } else {
            const char* name = topic.c_str() + prefixLength;
            WProperty* property = device->getPropertyById(name);
            if (property && property->isVisible(MQTT)) {
                if (length && !property->parse(body)) wlog->warning(F("Property not updated."));
                String formatted;
                const char* value = property->mqttValue(formatted);
                if (value) {
                    property->setUnChanged();
                    if (!publishMqtt((reply + topic).c_str(), value, device->isMqttRetain()))
                        property->setChanged();
                    else
                        // Older clients also listen for direct replies on this shorter topic.
                        publishMqtt((reply + name).c_str(), value, device->isMqttRetain());
                }
            }
        }
        if (reply.concat("properties")) mqttSendDeviceState(reply, device);
    }

    void serviceMqtt(unsigned long now) {
        if (!mqttClient) return;
        mqttClient->servicePendingStop();
        if (restartFlag || !isWifiConnected()) return;
        if (!isMqttConnected()) {
            if (now - lastMqttConnect < mqttRetryInterval) return;
            const bool ready = mqttReconnect();
            mqttRetryInterval = mqttLoginRejected() ? 300000UL : 30000UL;
            lastMqttConnect = millis();
            if (!ready) return;
        }
        mqttClient->loop();
        serviceHassDiscovery(millis());
    }

	bool mqttReconnect() {
        if (!ensureNetworkStrings()) return false;
		if (this->isSupportingMqtt() && this->isWifiConnected() && this->mqttClient != nullptr
			&& (!mqttClient->connected())
			&& (strcmp(getMqttServer(), "") != 0)
			&& (strcmp(getMqttPort(), "") != 0)) {
			logHeap(PSTR("mqttReconnect"));
            wlog->notice(F("Connect to MQTT server: %s; clientName: '%s'"),
                getMqttServer(), getClientName(true).c_str());

			
			// Attempt to connect
			this->mqttClient->setServer(getMqttServer(), String(getMqttPort()).toInt());
            const char* user = getMqttUser();
            const char* password = getMqttPassword();
            const bool useCredentials = *user || *password;
			if (mqttClient->connect(getClientName(true).c_str(),
					useCredentials ? user : nullptr,
                    useCredentials ? password : nullptr,
					((String)getMqttTopic()+"/"+MQTT_TELE+"/LWT").c_str(), 2, true, // willTopic, WillQos, willRetain
					"Offline", true// willMessage, cleanSession
					)) { //(mqttPassword != "" ? mqttPassword.c_str() : NULL))) {
				wlog->notice(F("Connected to MQTT server."));
				logHeap(PSTR("MQTT Connected"));

				//Send device structure and status

				WDevice *device = this->firstDevice;
				while (device != nullptr) {
					String topic("devices/");
					topic.concat(device->getId());
					WStringStream* response = getMQTTResponseStream();
					WJson json(response);
					json.beginObject();
					json.propertyString("url", "http://", getDeviceIp().toString().c_str(), "/things/", device->getId());
					json.propertyString("ip", getDeviceIp().toString().c_str());
					json.propertyString("topic", ((String)getMqttTopic()+"/"+MQTT_STAT+"/things/"+device->getId()).c_str());
					json.endObject();
					if (response->overflowed() || !mqttClient->publish(topic.c_str(), response->c_str())) {
                        mqttClient->abort();
                        return false;
                    }
					device = device->next;
				}
				logHeap(PSTR("devices"));
				//Subscribe to device specific topic
				String subscribeTopic=String(String(getMqttTopic()) + "/" + String(MQTT_CMND) + "/#");
				wlog->notice(F("Subscribing to Topic %s"),subscribeTopic.c_str());
				if (!mqttClient->subscribeConfirmed(subscribeTopic.c_str())) {
                    mqttClient->abort();
                    return false;
                }
				logHeap(PSTR("topicSubscribe"));
				notify(false);

#ifndef MINIMAL
                if (isSupportingMqttHASS()) {
                    // A previous connection may have dropped during discovery.
                    // Start a fresh delay, also if a retained birth precedes SUBACK.
                    hassDiscoveryPending = false;
                    if (!mqttClient->subscribeConfirmed("homeassistant/status")) {
                        mqttClient->abort();
                        return false;
                    }
                    requestHassDiscovery();
                }
#endif
	            if (!mqttClient->publish(((String)getMqttTopic()+"/"+MQTT_TELE+"/LWT").c_str(), "Online", true)) {
                mqttClient->abort();
                return false;
            }
			return true;
			} else {
				wlog->notice(F("Connection to MQTT server failed, rc=%d"), mqttClient->state());
				notify(false);
				return false;
			}
		} else {
			return false;
		}
	}
#endif

	void notify(bool sendState) {
#ifndef MINIMAL
		if (sendState) {
			WDevice *device = this->firstDevice;
			while (device != nullptr) {
				handleDeviceStateChange(device);
				device = device->next;
			}
		}
#endif
		if (onNotify) {
			onNotify();
		}
	}

    void printHttpButton(WCheckedPrint* page, const char* path, WebRequestMethod method, const char* title) const {
        if (method == HTTP_GET) {
            page->format(PSTR("<a href='/%s'>%s</a>"), path, title);
            return;
        }
        page->format(HTTP_BUTTON_BEGIN, path, method == HTTP_POST ? "post" : "get");
        if (method == HTTP_POST) page->format(HTTP_CSRF_INPUT, getCsrfToken());
        page->format(HTTP_BUTTON_END, title);
    }

	void handleHttpRootRequest(AsyncWebServerRequest *request) {
		wlog->notice(F("handleHttpRootRequest"));
		if (isWebServerRunning()) {
			if (restartFlag==nullptr) {			
				const char* name = getIdx();
#ifndef MINIMAL
                WCheckedPrint* page = httpHeader(request, name && *name ? name : "Thermostat", nullptr, 3096U, true);
#else
                WCheckedPrint* page = httpHeader(request, name && *name ? name : "Thermostat");
#endif
                if (!page) return;
                WDevice *device = firstDevice;
#ifndef MINIMAL
                for (WDevice* item = device; item; item = item->next) item->printHomeControls(page);
                if (request->hasParam("controls", false)) {
                    httpFooter(page);
                    sendHttpPage(request, page);
                    return;
                }
#endif
                page->print(F("<details class='tools'><summary>Settings &amp; maintenance</summary><nav class='menu' aria-label='Device settings'>"));
				printHttpButton(page, "wifi", HTTP_GET, PSTR("Configure Network"));
				while (device != nullptr) {
					if (device->isProvidingConfigPage()) {
						String s("Configure ");
						s.concat(device->getName());
						printHttpButton(page, device->getId(), HTTP_GET, s.c_str());
						//page->printAndReplace(FPSTR(HTTP_BUTTON_DEVICE), device->getId(), device->getName());
					}
					WPage *subpage = device->firstPage;
					while (subpage != nullptr) {
						String url =(String)device->getId()+"_"+(String)subpage->getId();
						if (url != "thermostat_schedules")
                            printHttpButton(page, url.c_str(), HTTP_GET, subpage->getTitle());
						subpage = subpage->next;
					}
					device = device->next;
				}
				printHttpButton(page, "firmware", HTTP_GET, PSTR("Update firmware"));
				printHttpButton(page, "info", HTTP_GET, "Info");
				page->print(F("</nav><details><summary>Restart device</summary>"));
				printHttpButton(page, "reset", HTTP_POST, "Reboot");
                page->print(F("</details></details>"));
				httpFooter(page);
				sendHttpPage(request, page);
			} else {
				WCheckedPrint* page = httpHeader(request, "Info");
            if (!page) return;
				page->print(restartFlag);
				page->print(F("<br><br>"));
				page->print(F("Module will reset in a few seconds..."));
                page->print(FPSTR(HTTP_HOME_BUTTON));
				httpFooter(page);
				sendHttpPage(request, page);
			}
		}
	}

	void handleHttpDeviceConfiguration(AsyncWebServerRequest *request, WDevice *device) {
		if (isWebServerRunning()) {
			wlog->notice(F("Device config page"));
			WCheckedPrint* page = httpHeader(request, device->getName());
            if (!page) return;
			printHttpCaption(page);
			device->printConfigPage(request, page);
			httpFooter(page);
			sendHttpPage(request, page);
		}
	}
	void handleHttpDevicePage(AsyncWebServerRequest *request, WDevice *device, WPage *subpage) {
		if (isWebServerRunning()) {
			wlog->notice(F("Device subpage"));
			// The schedules form fits here without cbuf's copy-before-free reallocations.
			WCheckedPrint* page = httpHeader(request, subpage->getTitle(), nullptr, 6144U);
            if (!page) return;
			printHttpCaption(page);
			subpage->printPage(request, page);
			httpFooter(page);
			sendHttpPage(request, page);
					}
	}

	void handleHttpDevicePageSubmitted(AsyncWebServerRequest *request, WDevice *device, WPage *subpage) {
		if (isWebServerRunning()) {
			wlog->notice(F("handleHttpDevicePageSubmitted "), device->getId());
			WCheckedPrint* page = httpHeader(request, subpage->getTitle());
            if (!page) return;
			printHttpCaption(page);
			subpage->submittedPage(request, page);
			page->format(HTTP_HOME_BUTTON);
			httpFooter(page);
			sendHttpPage(request, page);
			wlog->notice(F("handleHttpDevicePageSubmitted Done"));
		}
	}

	String ipToStr(const IPAddress& ip){
		if (ip.isSet()) return ip.toString();
		return "";
	}

	void handleHttpNetworkConfiguration(AsyncWebServerRequest *request) {
		if (isWebServerRunning()) {
            const char* password = getPassword();
            if (!password || !ensureNetworkStrings()) {
                settingsUnavailable(request); return;
            }
			// stop timer 
			// resetWifiTimeout
			if (wifiModeRunning == wnWifiMode_t::WIFIMODE_FALLBACK) this->apStartedAt=millis();
            if (recoveryApActive && request->client() && request->client()->localIP() == WiFi.softAPIP()) recoveryApStartedAt = millis();
            // Actual form size varies with the settings. Each additional block checks the transport reserve.
            WCheckedPrint* page = httpHeader(request, F("Network Configuration"), nullptr, 4096U);
            if (!page) return;
			printHttpCaption(page);
            page->format(HTTP_CONFIG_PAGE_BEGIN, ID_NETWORK, getCsrfToken());
            page->print(F("<details open autocapitalize='none' spellcheck='false'><summary>Wi-Fi</summary>"));

			page->format(HTTP_TEXT_FIELD, PSTR("Hostname:"), "i", 32, htmlEscapedString(getIdx()).c_str());
			page->format(HTTP_TEXT_FIELD, PSTR("Network name (2.4 GHz SSID, case sensitive)"), "s", 32, htmlEscapedString(getSsid()).c_str());

            page->print(F("<input type='hidden' name='wifiPasswordMode' value='1'>"));
            page->format(HTTP_PAGE_CONFIGURATION_OPTION, "keepWifiPassword", (*password ? HTTP_CHECKED : ""), "", PSTR("Keep saved Wi-Fi password"));
            page->print(F("<p id='p-help'>Uncheck to replace it. Use 8–63 bytes or 64 hex digits. Leave blank for an open network.</p>"));
            page->format(HTTP_PASSWORD_FIELD, PSTR("New Wi-Fi password"), "p", "p", "p", "p");
            page->print(F("<input type='hidden' name='authModePresent' value='1'>"));
            page->format(HTTP_PAGE_CONFIGURATION_OPTION, "authRequired", (isAuthenticationRequired() ? HTTP_CHECKED : ""),
                "", PSTR("Require administrator login (admin / WiFi password)"));
            page->print(F("<p>Use the thermostat WiFi setup buttons to open a local recovery AP for 5 minutes if you forget the login password. Settings are preserved.</p>"));
            page->print(F("<p>Login is required by default. If disabled, anyone who can reach this device can change settings or upload firmware. POST and browser form protections remain enabled.</p>"));
			page->format(HTTP_PAGE_CONFIGURATION_OPTION, "apfb", (this->isSupportingApFallback() ? HTTP_CHECKED : ""),
			"", HTTP_PAGE_CONFIIGURATION_OPTION_APFALLBACK);

            page->print(F("</details><details><summary>Advanced network settings</summary>"));
			page->format(HTTP_TEXT_FIELD, PSTR("AP BSSID (optional, AA:BB:CC:DD:EE:FF):"), "bssid", 17, getBssid().c_str());
            page->print(F("<p>Leave empty for automatic AP selection. With AP fallback enabled, a recovery AP opens after 2 minutes offline or a persistent static-IP gateway failure. A BSSID lock also enables offline recovery even if AP fallback is disabled. The WLAN connection stays locked to the selected AP.</p>"));
            // Static IP
            page->format(HTTP_PAGE_CONFIGURATION_OPTION, "staticIpEnabled", (this->isStaticIpEnabled() ? HTTP_CHECKED : ""),
				PSTR("id='staticIpEnabled' onclick='hideStaticIpGroup()'"), HTTP_PAGE_CONFIIGURATION_OPTION_STATIC_IP);
            page->print(FPSTR(HTTP_PAGE_CONFIGURATION_STATIC_IP_BEGIN));
			page->format(HTTP_TEXT_FIELD, PSTR("Static IP:"), "staticip", 15, htmlEscapedString(strlen(getStaticIp()) ? getStaticIp() : (!isSoftAP() ? ipToStr(WiFi.localIP()).c_str() : "")).c_str());
			page->format(HTTP_TEXT_FIELD, PSTR("Subnet Mask:"), "subnet", 15, htmlEscapedString(strlen(getStaticIp()) && strlen(getSubnetMask()) ? getSubnetMask() : (!isSoftAP() ? ipToStr(WiFi.subnetMask()).c_str() : "")).c_str());
			page->format(HTTP_TEXT_FIELD, PSTR("Gateway:"), "gateway", 15, htmlEscapedString(strlen(getGateway()) ? getGateway() : (!isSoftAP() ? ipToStr(WiFi.gatewayIP()).c_str() : "")).c_str());
			page->format(HTTP_TEXT_FIELD, PSTR("DNS1:"), "dns1", 15, htmlEscapedString(strlen(getDns1()) ? getDns1() : (!isSoftAP() ? ipToStr(WiFi.dnsIP(0)).c_str() : "")).c_str());
			page->format(HTTP_TEXT_FIELD, PSTR("DNS2:"), "dns2", 15, htmlEscapedString(strlen(getDns2()) ? getDns2() : (!isSoftAP() ? ipToStr(WiFi.dnsIP(1)).c_str() : "")).c_str());
			page->format(HTTP_PAGE_CONFIGURATION_STATIC_IP_END);

			page->print(F("</details><details id='mqtt' autocapitalize='none' spellcheck='false'><summary>MQTT</summary>"));
			//mqtt
			page->format(HTTP_PAGE_CONFIGURATION_OPTION, "mq", (this->isSupportingMqtt() ? HTTP_CHECKED : ""),
				PSTR("id='mqttEnabled' onclick='hideMqttGroup()'"), HTTP_PAGE_CONFIIGURATION_OPTION_MQTT);
			page->print(FPSTR(HTTP_PAGE_CONFIGURATION_MQTT_BEGIN));
			page->format(HTTP_TEXT_FIELD, PSTR("MQTT Server:"), "ms", 32, htmlEscapedString(getMqttServer()).c_str());
            page->format(PSTR("<label>MQTT port<input type='text' inputmode='numeric' name='mo' maxlength='5' value='%s'></label>"),
                         htmlEscapedString(getMqttPort()).c_str());
			page->format(HTTP_TEXT_FIELD, PSTR("MQTT User:"), "mu", 32, htmlEscapedString(getMqttUser()).c_str());
            page->print(F("<input type='hidden' name='mqttPasswordMode' value='1'>"));
            page->format(HTTP_PAGE_CONFIGURATION_OPTION, "keepMqttPassword", (strlen(getMqttPassword()) ? HTTP_CHECKED : ""), "", PSTR("Keep saved MQTT password"));
            page->print(F("<p id='mp-help'>Uncheck to replace it. Leave blank to clear it.</p>"));
            page->format(HTTP_PASSWORD_FIELD, PSTR("New MQTT password"), "mp", "mp", "mp", "mp");
			page->format(HTTP_TEXT_FIELD, PSTR("Base topic (e.g. therm/room)"), "mt", 64, htmlEscapedString(getMqttTopic()).c_str());

			page->format(HTTP_PAGE_CONFIGURATION_OPTION, PSTR("mqhass"), (this->isSupportingMqttHASS() ? HTTP_CHECKED : ""),
				"", HTTP_PAGE_CONFIIGURATION_OPTION_MQTTHASS);
			page->format(HTTP_PAGE_CONFIGURATION_OPTION, PSTR("mqsv"), (this->isSupportingMqttSingleValues() ? HTTP_CHECKED : ""),
				"", HTTP_PAGE_CONFIIGURATION_OPTION_MQTTSINGLEVALUES);

			page->format(HTTP_PAGE_CONFIGURATION_MQTT_END);
            page->print(F("</details>"));
			page->format(HTTP_CONFIG_SAVEANDREBOOT_BUTTON);
			page->format(HTTP_HOME_BUTTON);
			httpFooter(page);
			sendHttpPage(request, page);
		}
	}

    void queueNetworkSave(AsyncWebServerRequest* request) {
#ifdef MINIMAL
        handleHttpSave(request);
#else
        // Retiring discovery on the old broker may yield. Hold one weak request until loop().
        if (!pendingNetworkSave.expired() || restartFlag || updateRunning) request->send(409);
        else pendingNetworkSave = request->pause();
#endif
    }

#ifndef MINIMAL
    void serviceNetworkSave() {
        if (auto request = pendingNetworkSave.lock()) {
            if (restartFlag || updateRunning) request->send(409);
            else if (authorize(request.get(), true)) handleHttpSave(request.get());
            pendingNetworkSave.reset();
        }
    }
#endif

	void handleHttpSave(AsyncWebServerRequest *request) {
		if (isWebServerRunning()) {
            if (!ensureNetworkStrings()) {
                settingsUnavailable(request); return;
            }
#ifdef MINIMAL
            // Migrating an old network layout can move the application fields that follow it.
            if (!settings->getSettingsNetworkIsCurrent() && (settings->existsSettingsNetwork() ||
                (settingsOld && settingsOld->existsSettingsNetwork()))) {
                request->send(409, CT_TEXT_PLAIN, "Install the full firmware before changing legacy network settings.");
                return;
            }
#endif
            const bool authenticationRequired = request->hasParam("authModePresent", true)
                ? getValueOrEmpty(request, "authRequired") == "true" : isAuthenticationRequired();
            const String& bssidValue = getValueOrEmpty(request, "bssid");
            uint8_t address[6]{};
            if (bssidValue.length() && !parseBssid(bssidValue, address)) {
                request->send(400, CT_TEXT_PLAIN, "Invalid AP BSSID; use AA:BB:CC:DD:EE:FF or leave empty"); return;
            }
            struct Field { const char* parameter; const char* setting; };
            const Field fields[] = {{"i",PROP_IDX},{"s",PROP_SSID},{"p",PROP_PASSWORD},
                {"ms",PROP_MQTTSERVER},{"mo",PROP_MQTTPORT},{"mu",PROP_MQTTUSER},
                {"mp",PROP_MQTTPASSWORD},{"mt",PROP_MQTTTOPIC},
                {"staticip",PROP_STATICIP},{"subnet",PROP_SUBNETMASK},{"gateway",PROP_GATEWAY},{"dns1",PROP_DNS1},{"dns2",PROP_DNS2}};
            for (const Field& field : fields) {
                const String& value = getValueOrEmpty(request, field.parameter);
                const unsigned maximum = !strcmp(field.parameter, "p") || !strcmp(field.parameter, "mp") || !strcmp(field.parameter, "mt") ? 64U :
                    !strcmp(field.parameter, "i") || !strcmp(field.parameter, "mu") ? 32U : settings->getSetting(field.setting)->getLength();
                if (!request->hasParam(field.parameter, true) || value.length() > maximum || strlen(value.c_str()) != value.length()) {
                    request->send(400, CT_TEXT_PLAIN, "Missing or oversized network setting"); return;
                }
            }
            const String& port = getValueOrEmpty(request, "mo");
            const String& topic = getValueOrEmpty(request, "mt");
            const bool keepPassword = request->hasParam("wifiPasswordMode", true)
                ? getValueOrEmpty(request, "keepWifiPassword") == "true" : getValueOrEmpty(request, "p") == FORM_PW_NOCHANGE;
            const String& submittedPassword = getValueOrEmpty(request, "p");
            const char* wifiSecret = keepPassword ? getPassword() : submittedPassword.c_str();
            if (!wifiSecret) { settingsUnavailable(request); return; }
            String password(wifiSecret);
            if (password.length() != strlen(wifiSecret)) {
                request->send(503, CT_TEXT_PLAIN, "Not enough memory to save network settings"); return;
            }
            if (!keepPassword && !WWifiPassword::valid(password)) {
                request->send(400, CT_TEXT_PLAIN, "WiFi password must be empty, 8-63 bytes, or 64 hexadecimal digits"); return;
            }
            if (authenticationRequired && !password.length()) {
                request->send(400, CT_TEXT_PLAIN, "Set a WiFi password or disable administrator login"); return;
            }
            char* end;
            const long number = strtol(port.c_str(), &end, 10);
            if ((port.length() && (*end || number < 1 || number > 65535)) || topic.indexOf("+") >= 0 || topic.indexOf("#") >= 0) {
                request->send(400, CT_TEXT_PLAIN, "Invalid MQTT port or topic"); return;
            }
            if (getValueOrEmpty(request, "staticIpEnabled") == "true") {
                if (!validStaticNetwork(getValueOrEmpty(request, "staticip"), getValueOrEmpty(request, "subnet"), getValueOrEmpty(request, "gateway"))) {
                    request->send(400, CT_TEXT_PLAIN, "Invalid static IPv4 address, subnet mask or gateway"); return;
                }
                IPAddress address;
                for (const char* parameter : {"dns1", "dns2"}) {
                    const String& value = getValueOrEmpty(request, parameter);
                    if (value.length() && !parseIpv4(value.c_str(), address)) {
                        request->send(400, CT_TEXT_PLAIN, "Invalid DNS address"); return;
                    }
                }
            }
            const bool keepMqttPassword = request->hasParam("mqttPasswordMode", true)
                ? getValueOrEmpty(request, "keepMqttPassword") == "true" : getValueOrEmpty(request, "mp") == FORM_PW_NOCHANGE;
            const String& submittedMqttPassword = getValueOrEmpty(request, "mp");
            const char* mqttSecret = keepMqttPassword ? getMqttPassword() : submittedMqttPassword.c_str();
            const String& name = getValueOrEmpty(request, "i");
            const String& user = getValueOrEmpty(request, "mu");
            const String fullNetworkStrings[] = {name, user, String(mqttSecret), topic};
            if (fullNetworkStrings[0].length() != name.length() || fullNetworkStrings[1].length() != user.length() ||
                fullNetworkStrings[2].length() != strlen(mqttSecret) || fullNetworkStrings[3].length() != topic.length()) {
                request->send(503, CT_TEXT_PLAIN, "Not enough memory to save network settings"); return;
            }
#ifndef MINIMAL
            // The legacy identity field is at most 16 bytes. Keep it across the transaction.
            char oldIdx[17];
            strlcpy(oldIdx, idx->c_str(), sizeof(oldIdx));
#endif
            if (!settings->beginUpdate(true)) {
                request->send(503, CT_TEXT_PLAIN, "Settings storage unavailable; no changes saved"); return;
            }
            const bool extensionsStaged = networkStrings.save(fullNetworkStrings, true) &&
                WWifiPassword::save(getValueOrEmpty(request, "s").c_str(), password, true) &&
                (!request->hasParam("bssid", true) || saveBssid(address, bssidValue.length() != 0, true));
#ifndef MINIMAL
            // These changes retire the discovery topics on the currently connected broker.
            // A base-topic or model change only updates the payload at the same discovery IDs.
            const bool retireDiscovery = fullNetworkStrings[0] != getIdx() ||
                getValueOrEmpty(request, "mq") != "true" || getValueOrEmpty(request, "mqhass") != "true" ||
                getValueOrEmpty(request, "ms") != settings->getString(PROP_MQTTSERVER) ||
                (port.length() ? number : 1883) != String(settings->getString(PROP_MQTTPORT)).toInt();
#endif			
			this->idx->setString(name.c_str());
			this->ssid->setString(getValueOrEmpty(request, "s").c_str());
			settings->setString(PROP_PASSWORD, password.c_str());
			settings->setString(PROP_MQTTSERVER, getValueOrEmpty(request, "ms").c_str());
			settings->setString(PROP_MQTTPORT, port.length() ? port.c_str() : "1883");
			settings->setString(PROP_MQTTUSER, user.c_str());
			settings->setString(PROP_MQTTPASSWORD, fullNetworkStrings[2].c_str());
			this->mqttBaseTopic->setString(topic.c_str());
			byte nb1 = NETBITS1_RECOVERY_MIGRATED;
			if (getValueOrEmpty(request, "mq").equals("true")) nb1 |= NETBITS1_MQTT;
			if (getValueOrEmpty(request, "mqhass").equals("true")) nb1 |= NETBITS1_HASS;
			if (getValueOrEmpty(request, "apfb").equals("true")) nb1 |= NETBITS1_APFALLBACK;
			if (getValueOrEmpty(request, "mqsv").equals("true")) nb1 |= NETBITS1_MQTTSINGLEVALUES;
			if (getValueOrEmpty(request, "staticIpEnabled").equals("true")) nb1 |= NETBITS1_STATIC_IP;
            if (!authenticationRequired) nb1 |= NETBITS1_AUTH_DISABLED;

			settings->setByte(PROP_NETBITS1, nb1);
			wlog->notice(F("supportingMqtt set to: %d"), nb1);

            wlog->notice(F("staticIpEnabled set to: %d"), nb1);
            settings->setString(PROP_STATICIP, getValueOrEmpty(request, "staticip").c_str());
            settings->setString(PROP_SUBNETMASK, getValueOrEmpty(request, "subnet").c_str());
            settings->setString(PROP_GATEWAY, getValueOrEmpty(request, "gateway").c_str());
            settings->setString(PROP_DNS1, getValueOrEmpty(request, "dns1").c_str());
            settings->setString(PROP_DNS2, getValueOrEmpty(request, "dns2").c_str());

            if (!settings->endUpdate(extensionsStaged)) {
                request->send(500, CT_TEXT_PLAIN, "Failed to save settings; changes not applied. Check storage before rebooting."); return;
            }
            const __FlashStringHelper* savedMessage = F("Settings saved.");
#ifndef MINIMAL
            if (retireDiscovery && isSupportingMqtt() && isSupportingMqttHASS()) {
                // Extended names stay cached until loadAndMigrate below. Restore the legacy
                // field temporarily for short names. Active MQTT flags still describe this session.
                settings->writesEnabled = false;
                idx->setString(oldIdx);
                if (!isMqttConnected() || !sendMqttHassAutodiscover(true))
                    savedMessage = F("Settings saved. Could not clear old Home Assistant discovery. Check retained configs on the previous broker.");
                idx->setString(fullNetworkStrings[0].c_str());
                settings->writesEnabled = true;
            }
#endif
            extendedWifiPassword = password.length() > 32 ? std::move(password) : String();
            wifiPasswordReady = true;
            const char* legacyStrings[] = {idx->c_str(), settings->getString(PROP_MQTTUSER), settings->getString(PROP_MQTTPASSWORD), mqttBaseTopic->c_str()};
            networkStrings.loadAndMigrate(legacyStrings, nullptr);

			this->restart(request, savedMessage);
			// we must not here this->supportingMqtt -> if it _was_ disabled and we're going to enable it here
			// mqtt would not be initialized but would be used immediately
		}
	}

	void handleHttpSaveDeviceConfiguration(AsyncWebServerRequest *request, WDevice *device) {
		if (isWebServerRunning()) {
            if (!settings->writesEnabled) { request->send(503, CT_TEXT_PLAIN, "Settings storage unavailable; network migration must succeed before saving"); return; }
			wlog->notice(F("handleHttpSaveDeviceConfiguration "), device->getId());
            if (!settings->beginUpdate()) { request->send(503); return; }
            device->saveConfigPage(request);
            const bool valid = !httpResponseStarted(request);
            const bool saved = settings->endUpdate(valid);
            if (!valid) return;
            if (!saved) { request->send(500, CT_TEXT_PLAIN, "Failed to save device settings; changes not applied"); return; }
			if (device->isConfigNeedsReboot()){
				wlog->notice(F("Reboot"));
				this->restart(request, F("Device settings saved."));
			} else {
				this->webReturnStatusPage(request, F("Device settings saved."), "");
			}
			wlog->notice(F("handleHttpSaveDeviceConfiguration Done"));
		}
	}

	void handleHttpInfo(AsyncWebServerRequest *request) {
		if (isWebServerRunning()) {
			WCheckedPrint* page = httpHeader(request, "Info");
            if (!page) return;
			printHttpCaption(page);
            if (!isWifiConnected()) page->print(F("<p>Wi-Fi disconnected. <a href='/wifi'>Check Wi-Fi settings</a></p>"));
#ifndef MINIMAL
            else if (isSupportingMqtt() && !isMqttConnected()) {
                page->print(mqttLoginRejected() ? F("<p>MQTT login rejected. ") : F("<p>MQTT disconnected. "));
                page->print(F("<a href='/wifi#mqtt'>Check MQTT settings</a></p>"));
            }
#endif
            page->print(F("<details><summary>Device diagnostics</summary>"));
			page->print(F("<p><a href='https://github.com/labodj/WThermostatBeca-labo'>WThermostat-Labo on GitHub</a> &middot; <a href='https://github.com/labodj/WThermostatBeca-labo/issues'>Report an issue</a></p>"));
			page->print(F("<table><caption>Device diagnostics</caption><tbody>"));
			// header
			page->print(F("<tr><th colspan='2' scope='rowgroup'>Main</th></tr>"));


			htmlTableRowTitle(page, F("Chip ID:"));
			page->print(ESP.getChipId());
			htmlTableRowEnd(page);

			htmlTableRowTitle(page, F("Flash Chip ID:"));
			page->print(ESP.getFlashChipId());
			htmlTableRowEnd(page);

			htmlTableRowTitle(page, F("IDE Flash Size:"));
			page->print(ESP.getFlashChipSize());
			htmlTableRowEnd(page);

			htmlTableRowTitle(page, F("Real Flash Size:"));
			page->print(ESP.getFlashChipRealSize());
			htmlTableRowEnd(page);

			htmlTableRowTitle(page, F("IP address:"));
			page->print(this->getDeviceIp().toString());
			htmlTableRowEnd(page);

			htmlTableRowTitle(page, F("MAC address:"));
			page->print(WiFi.macAddress());
			htmlTableRowEnd(page);

            htmlTableRowTitle(page, F("Connected AP BSSID:"));
            page->print(isWifiConnected() ? WiFi.BSSIDstr() : String("Disconnected"));
            htmlTableRowEnd(page);
            htmlTableRowTitle(page, F("AP BSSID lock:"));
            page->print(bssidLocked ? getBssid() : String("Automatic"));
            htmlTableRowEnd(page);

			htmlTableRowTitle(page, F("Current WiFi RSSI:"));
			page->print(WiFi.RSSI());
			page->print(" dBm");
			htmlTableRowEnd(page);

#ifndef MINIMAL
            htmlTableRowTitle(page, F("MQTT connection:"));
            if (!isSupportingMqtt()) page->print(F("Disabled"));
            else if (!*getMqttServer()) page->print(F("Broker not configured"));
            else if (!isWifiConnected()) page->print(F("Waiting for Wi-Fi"));
            else if (isMqttConnected()) page->print(F("Connected"));
            else if (mqttLoginRejected())
                page->print(F("Broker rejected login. Check credentials and permissions. Retrying every 5 minutes."));
            else page->print(F("Disconnected. Retrying automatically."));
            htmlTableRowEnd(page);
#endif

			htmlTableRowTitle(page, F("Flash Chip size:"));
			page->print(ESP.getFlashChipSize());
			page->print(STR_BYTE);
			htmlTableRowEnd(page);

			htmlTableRowTitle(page, F("Current sketch size:"));
			page->print(ESP.getSketchSize());
			page->print(STR_BYTE);
			htmlTableRowEnd(page);

			htmlTableRowTitle(page, F("Available sketch size:"));
			page->print(firmwareUploadCapacity());
			page->print(STR_BYTE);
			htmlTableRowEnd(page);

			htmlTableRowTitle(page, F("Free heap size:"));
			page->print(ESP.getFreeHeap());
			page->print(STR_BYTE);
			htmlTableRowEnd(page);

			htmlTableRowTitle(page, F("Largest free heap block:"));
			page->print(ESP.getMaxFreeBlockSize());
			page->print(STR_BYTE);
			htmlTableRowEnd(page);

			htmlTableRowTitle(page, F("Heap fragmentation:"));
			page->print(ESP.getHeapFragmentation());
			page->print(" %");
			htmlTableRowEnd(page);

            htmlTableRowTitle(page, F("Reset reason:"));
            page->print(htmlEscapedString(ESP.getResetReason().c_str()));
            htmlTableRowEnd(page);
            htmlTableRowTitle(page, F("Reset details:"));
            page->print(htmlEscapedString(ESP.getResetInfo().c_str()));
            htmlTableRowEnd(page);
			
			htmlTableRowTitle(page, F("Uptime:"));
			unsigned long secs = static_cast<unsigned long>(micros64() / 1000000ULL);
			unsigned int days = secs / (60UL * 60 * 24);
			secs -= days * (60UL * 60 * 24);
			unsigned int hours = secs / (60UL * 60);
			secs -= hours * (60UL * 60);
			unsigned int minutes = secs / 60;
			secs -= minutes * 60UL;
			page->format("%ud, %uh, %um, %lus",
			days, hours, minutes, secs);
			htmlTableRowEnd(page);

			WDevice *device = this->firstDevice;
			while (device != nullptr) {
				if (device->hasInfoPage()){
					page->print(F("</tbody><tbody><tr><th colspan='2' scope='rowgroup'>"));
					page->print(device->getName());
					page->print(F("</th></tr>"));
					device->printInfoPage(page);
				}
				device = device->next;
			}
			page->print(F("</tbody></table></details>"));
			page->print(FPSTR(HTTP_HOME_BUTTON));
			httpFooter(page);
			sendHttpPage(request, page);
		}
	}

	/** Handle the reset page */
	void handleHttpReset(AsyncWebServerRequest *request) {
		if (isWebServerRunning()) {
			this->restart(request, F("Resetting was caused manually by web interface. "));
		}
	}

	void printHttpCaption(WCheckedPrint* page) {
		page->print(F("<p class='identity'><strong>"));
		// Display branding is separate from the legacy name used by device identities.
		page->print(F("WThermostat-Labo"));
		page->print(F("</strong> "));
		page->print(" ");
		page->print(htmlEscapedString(firmwareVersion.c_str()));
		page->print(debug ? " (debug)" : "");
		if (getIdx()){
			page->print(F(" &middot; "));
			page->print(htmlEscapedString(getIdx()));
		}
        page->print(F("</p>"));

	}

	template<class T, typename ... Args> WCheckedPrint * httpHeader(AsyncWebServerRequest *request, T title, const __FlashStringHelper * HeaderAdditional, size_t bufferSize = 3096U, bool homeScript = false) {
        if (!isWebServerRunning()) return nullptr;
        // Authentication/origin checks are complete; HTML renderers need no headers.
        request->removeHeaders();
        // Page blocks need total capacity, not one contiguous allocation for the whole page.
        const size_t freeHeap = ESP.getFreeHeap();
        const size_t reserve = WPageResponse::transportReserve;
        auto busy = [request]() -> WCheckedPrint* {
            request->send(503, "text/plain", "Device busy. Close Live WebLog or another device tab and reload this page.");
            return nullptr;
        };
        if (ESP.getMaxFreeBlockSize() < 1024U || freeHeap < reserve || bufferSize > freeHeap - reserve) return busy();
        WPageResponse* const response = new (std::nothrow) WPageResponse(CT_TEXT_HTML);
        if (!response) return busy();
        WCheckedPrint* const page = new (std::nothrow) WCheckedPrint(response);
        if (!page) { delete response; return busy(); }
        const String escapedTitle = htmlEscapedString(String(title).c_str());
		page->format(HTTP_HEAD_BEGIN, htmlEscapedString(getIdx()).c_str(), escapedTitle.c_str());
		page->format(homeScript ? PSTR("<script defer src='/home.js?%s'></script>") : HTTP_HEAD_SCRIPT, getFirmwareVersion().c_str());
		page->format(HTTP_HEAD_STYLE, getFirmwareVersion().c_str());
		if (HeaderAdditional!=nullptr) page->print(FPSTR(HeaderAdditional));
		page->print(FPSTR(HTTP_HEAD_END));
        page->format("<h1>%s</h1>", escapedTitle.c_str());
        response->addHeader("Cache-Control", "no-store");
        if (!page->ok()) { sendHttpPage(request, page); return nullptr; }
		return page;
	}

	template<class T, typename ... Args> WCheckedPrint * httpHeader(AsyncWebServerRequest *request, T title) {
		return httpHeader(request, title, NULL); 
	}

	void httpFooter(WCheckedPrint  *page) {
		if (!isWebServerRunning()) return;
		page->print(FPSTR(HTTP_BODY_END));
	}

    static void sendHttpPage(AsyncWebServerRequest* request, WCheckedPrint* page) {
        auto* response = static_cast<WPageResponse*>(page->getTarget());
        const bool complete = page->ok();
        delete page;
        if (!complete) {
            delete response;
            request->send(503, CT_TEXT_PLAIN, "Not enough memory to build this page. Close Live WebLog or other device tabs and retry.");
            return;
        }
        request->send(response);
    }


	String getClientName(bool lowerCase) {
		String result = (applicationName.equals("") ? "ESP" : String(applicationName));
		result.replace(" ", "-");
		if (lowerCase) {
			result.replace("-", "");
			result.toLowerCase();
		}
		//result += "_";
		String chipId = String(ESP.getChipId());
		const size_t maxNameLength = 32 - chipId.length() - 1;
		if (result.length() > maxNameLength) {
			result = result.substring(0, maxNameLength);
		}
		return result + "-" + chipId;
	}

	String getHostName() {
		String hostName = getIdx();
		hostName.replace(".", "-");
		hostName.replace(" ", "-");
		if (hostName.equals("")) {
			hostName = getClientName(false);
		}
		return hostName;
	}

	void handleHttpFirmwareUpdate(AsyncWebServerRequest *request) {
		if (isWebServerRunning()) {
			WCheckedPrint* page = httpHeader(request, F("Firmware update"));
            if (!page) return;
			printHttpCaption(page);
			page->print(F("<p><a href='https://github.com/labodj/WThermostatBeca-labo/releases'>Download firmware and read release notes on GitHub</a></p>"));
			page->format(HTTP_FORM_FIRMWARE, getCsrfToken());
            page->format(PSTR("<p>Maximum OTA upload: <b id='capacity'>%u</b>"), static_cast<unsigned>(firmwareUploadCapacity()));
			page->print(STR_BYTE);
            page->print(F(". Keep power connected during the update.</p>"));
			httpFooter(page);
			sendHttpPage(request, page);
		}
	}

	const __FlashStringHelper* getFirmwareUpdateErrorMessage() {
		switch (Update.getError()) {
		case UPDATE_ERROR_OK:
			return F("No Error");
		case UPDATE_ERROR_WRITE:
			return F("Flash Write Failed");
		case UPDATE_ERROR_ERASE:
			return F("Flash Erase Failed");
		case UPDATE_ERROR_READ:
			return F("Flash Read Failed");
		case UPDATE_ERROR_SPACE:
			return F("Not Enough Space");
		case UPDATE_ERROR_SIZE:
			return F("Bad Size Given");
		case UPDATE_ERROR_STREAM:
			return F("Stream Read Timeout");
		case UPDATE_ERROR_MD5:
			return F("MD5 Failed: ");
		case UPDATE_ERROR_SIGN:
			return F("Signature verification failed");
		case UPDATE_ERROR_FLASH_CONFIG:
			return F("Flash config wrong.");
		case UPDATE_ERROR_NEW_FLASH_CONFIG:
			return F("New Flash config wrong.");
		case UPDATE_ERROR_MAGIC_BYTE:
			return F("Magic byte is wrong, not 0xE9");
		case UPDATE_ERROR_BOOTSTRAP:
			return F("Invalid bootstrapping state, reset ESP8266 before updating");
		default:
			return F("UNKNOWN");
		}
	}

	void setFirmwareUpdateError(const String& msg) {
		firmwareUpdateError = getFirmwareUpdateErrorMessage();
		String s = msg + firmwareUpdateError;
		wlog->notice(F("%s"), s.c_str());
	}

	void webReturnStatusPage(AsyncWebServerRequest *request, const __FlashStringHelper* reasonMessage1, const char* reasonMessage2) {
		WCheckedPrint* page = httpHeader(request, reasonMessage1);
            if (!page) return;
		printHttpCaption(page);
		page->format(HTTP_SAVED, reinterpret_cast<const char*>(reasonMessage1), reasonMessage2);
		page->format(HTTP_HOME_BUTTON);
		httpFooter(page);
		sendHttpPage(request, page);
	}
	
	void restart(AsyncWebServerRequest *request, const __FlashStringHelper* reasonMessage) {
		this->restartFlag = reasonMessage;
		webReturnStatusPage(request, reasonMessage, "ESP reboots now...");
	}

	bool loadSettings(){
		wlog->trace(F("loading settings, getNetworkSettingsVersion: 0x%02x"), settings->getNetworkSettingsVersion());
		if (settingsOld){
			settings->reallyReadSettings=false;
			settingsOld->reallyReadSettings = settingsOld->existsSettingsNetwork();
			if (settingsOld->getNetworkSettingsVersion()==NETWORKSETTINGS_PRE_FAS114){
				wlog->notice(F("Reading NetworkSettings PRE_FAS114"));
				settingsOld->setString(PROP_IDX, 32, "");
				settingsOld->setString(PROP_SSID, 32, "");
				settingsOld->setString(PROP_PASSWORD, 32, "");
				settingsOld->setByte(PROP_NETBITS1, (NETBITS1_MQTT | NETBITS1_HASS));
				settingsOld->setString(PROP_MQTTSERVER, 32, "");
				settingsOld->setString(PROP_MQTTPORT, 4, "1883");
				settingsOld->setString(PROP_MQTTUSER, 32, "");
				settingsOld->setString(PROP_MQTTPASSWORD, 64, "");
				settingsOld->setString(PROP_MQTTTOPIC, 64, "");
			} else if (settingsOld->getNetworkSettingsVersion()==NETWORKSETTINGS_PRE_102 || settingsOld->getNetworkSettingsVersion()==NETWORKSETTINGS_PRE_109){
				wlog->notice(F("Reading NetworkSettings PRE_109/PRE_102"));
				settingsOld->setString(PROP_IDX, 32, "");
				settingsOld->setString(PROP_SSID, 64, "");
				settingsOld->setString(PROP_PASSWORD, 32, "");
				settingsOld->setByte(PROP_NETBITS1, (NETBITS1_MQTT | NETBITS1_HASS));
				settingsOld->setString(PROP_MQTTSERVER, 32, "");
				settingsOld->setString(PROP_MQTTPORT, 4, "1883");
				settingsOld->setString(PROP_MQTTUSER, 32, "");
				settingsOld->setString(PROP_MQTTPASSWORD, 64, "");
				settingsOld->setString(PROP_MQTTTOPIC, 64, "");
				if (settingsOld->getNetworkSettingsVersion()==NETWORKSETTINGS_PRE_109){
					wlog->notice(F("Reading NetworkSettings PRE_109"));
					settingsOld->setString(PROP_MQTTSTATETOPIC, 16, DEFAULT_TOPIC_STATE); // unused
					settingsOld->setString(PROP_MQTTSETTOPIC, 16, DEFAULT_TOPIC_SET); // unused
				}
            } else if (settingsOld->getNetworkSettingsVersion()==NETWORKSETTINGS_PRE_FAS123){
                wlog->notice(F("Reading NetworkSettings PRE_FAS123"));
				settingsOld->setString(PROP_IDX, 16, "");
				settingsOld->setString(PROP_SSID, 32, "");
				settingsOld->setString(PROP_PASSWORD, 32, "");
				settingsOld->setByte(PROP_NETBITS1, (NETBITS1_MQTT | NETBITS1_HASS));
				settingsOld->setString(PROP_MQTTSERVER, 32, "");
				settingsOld->setString(PROP_MQTTPORT, 4, "1883");
				settingsOld->setString(PROP_MQTTUSER, 16, "");
				settingsOld->setString(PROP_MQTTPASSWORD, 32, "");
				settingsOld->setString(PROP_MQTTTOPIC, 32, "");
				settingsOld->setString(PROP_MQTTSTATETOPIC, 16, DEFAULT_TOPIC_STATE); // unused
				settingsOld->setString(PROP_MQTTSETTOPIC, 16, DEFAULT_TOPIC_SET); // unused
            } else if (settingsOld->getNetworkSettingsVersion()==NETWORKSETTINGS_PR2){
				wlog->notice(F("Reading NetworkSettings NETWORKSETTINGS_PR2"));
				settingsOld->setString(PROP_IDX, 16, "");
				settingsOld->setString(PROP_SSID, 32, "");
				settingsOld->setString(PROP_PASSWORD, 32, "");
				settingsOld->setByte(PROP_NETBITS1, (NETBITS1_MQTT | NETBITS1_HASS));
				settingsOld->setString(PROP_MQTTSERVER, 32, "");
				settingsOld->setString(PROP_MQTTPORT, 4, "1883");
				settingsOld->setString(PROP_MQTTUSER, 16, "");
				settingsOld->setString(PROP_MQTTPASSWORD, 32, "");
				settingsOld->setString(PROP_MQTTTOPIC, 32, "");
				settingsOld->setString(PROP_MQTTSTATETOPIC, 16, DEFAULT_TOPIC_STATE); // unused
				settingsOld->setString(PROP_MQTTSETTOPIC, 16, DEFAULT_TOPIC_SET); // unused
				settingsOld->setString(PROP_STATICIP, 15, "");
				settingsOld->setString(PROP_SUBNETMASK, 15, "");
				settingsOld->setString(PROP_GATEWAY, 15, "");
				settingsOld->setString(PROP_DNS1, 15, "");
				settingsOld->setString(PROP_DNS2, 15, "");
			} else {
				// network settings is the same than current - but application differs. We need to fill settingsOld, that reading app setting starts at right position
				wlog->notice(F("Reading NetworkSettings CURRENT"));
				settingsOld->setString(PROP_IDX, 16, "");
				settingsOld->setString(PROP_SSID, 32, "");
				settingsOld->setString(PROP_PASSWORD, 32, "");
				settingsOld->setByte(PROP_NETBITS1, (NETBITS1_MQTT | NETBITS1_HASS));
				settingsOld->setString(PROP_MQTTSERVER, 32, "");
				settingsOld->setString(PROP_MQTTPORT, 5, "1883");
				settingsOld->setString(PROP_MQTTUSER, 16, "");
				settingsOld->setString(PROP_MQTTPASSWORD, 32, "");
				settingsOld->setString(PROP_MQTTTOPIC, 32, "");
				settingsOld->setString(PROP_STATICIP, 15, "");
				settingsOld->setString(PROP_SUBNETMASK, 15, "");
				settingsOld->setString(PROP_GATEWAY, 15, "");
				settingsOld->setString(PROP_DNS1, 15, "");
				settingsOld->setString(PROP_DNS2, 15, "");
			}
            settingsOld->reallyReadSettings = settingsOld->existsSettingsApplication() ||
                settingsOld->getApplicationSettingsVersion() == settingsOld->getApplicationSettingsCurrent() - 1;
		} else {
			settings->reallyReadSettings=true;
		}

	
		wlog->notice(F("Starting to fill new settings"));
		this->idx = settings->setString(PROP_IDX, 16,
			(settingsOld && settingsOld->existsSetting(PROP_IDX) ? settingsOld->getString(PROP_IDX) : this->getClientName(true).c_str()));
		this->ssid = settings->setString(PROP_SSID, 32, (settingsOld && settingsOld->existsSetting(PROP_SSID) ? settingsOld->getString(PROP_SSID) : ""));
		settings->setString(PROP_PASSWORD, 32, (settingsOld && settingsOld->existsSetting(PROP_PASSWORD) ? settingsOld->getString(PROP_PASSWORD) : ""));
		WProperty* netBits1 = settings->setByte(PROP_NETBITS1, (settingsOld && settingsOld->existsSetting(PROP_NETBITS1) ? settingsOld->getByte(PROP_NETBITS1) : (NETBITS1_MQTT | NETBITS1_HASS)));
		settings->setString(PROP_MQTTSERVER, 32, (settingsOld && settingsOld->existsSetting(PROP_MQTTSERVER) ? settingsOld->getString(PROP_MQTTSERVER) : ""));
		settings->setString(PROP_MQTTPORT, 5, (settingsOld && settingsOld->existsSetting(PROP_MQTTPORT) ? settingsOld->getString(PROP_MQTTPORT) : "1883"));
		settings->setString(PROP_MQTTUSER, 16, (settingsOld && settingsOld->existsSetting(PROP_MQTTUSER) ? settingsOld->getString(PROP_MQTTUSER) : ""));
		settings->setString(PROP_MQTTPASSWORD, 32, (settingsOld && settingsOld->existsSetting(PROP_MQTTPASSWORD) ? settingsOld->getString(PROP_MQTTPASSWORD) : ""));
		this->mqttBaseTopic = settings->setString(PROP_MQTTTOPIC, 32, (settingsOld && settingsOld->existsSetting(PROP_MQTTTOPIC) ? settingsOld->getString(PROP_MQTTTOPIC) : getIdx()));

        const char* legacyStrings[] = {idx->c_str(), settings->getString(PROP_MQTTUSER), settings->getString(PROP_MQTTPASSWORD), mqttBaseTopic->c_str()};
        WNetworkStrings::FieldValues oldStrings{};
        if (settingsOld) {
            oldStrings[0] = settingsOld->getString(PROP_IDX);
            oldStrings[1] = settingsOld->getString(PROP_MQTTUSER);
            oldStrings[2] = settingsOld->getString(PROP_MQTTPASSWORD);
            oldStrings[3] = settingsOld->getString(PROP_MQTTTOPIC);
        }
        settings->writesEnabled = networkStrings.loadAndMigrate(legacyStrings, settingsOld ? &oldStrings : nullptr);
        if (!settings->writesEnabled) wlog->error(F("Network migration could not preserve full values; settings writes disabled"));

        if (netBits1->getByte() == 0xFF) netBits1->setByte(NETBITS1_MQTT | NETBITS1_HASS);
        // Network services keep their boot configuration until a successful save restarts the ESP.
        activeNetworkFlags = netBits1->getByte();

        this->staticIp = settings->setString(PROP_STATICIP, 15, (settingsOld && settingsOld->existsSetting(PROP_STATICIP) ? settingsOld->getString(PROP_STATICIP) : ""));
        this->subnetMask = settings->setString(PROP_SUBNETMASK, 15, (settingsOld && settingsOld->existsSetting(PROP_SUBNETMASK) ? settingsOld->getString(PROP_SUBNETMASK) : "255.255.255.0"));
        this->gateway = settings->setString(PROP_GATEWAY, 15, (settingsOld && settingsOld->existsSetting(PROP_GATEWAY) ? settingsOld->getString(PROP_GATEWAY) : ""));
        this->dns1 = settings->setString(PROP_DNS1, 15, (settingsOld && settingsOld->existsSetting(PROP_DNS1) ? settingsOld->getString(PROP_DNS1) : ""));
        this->dns2 = settings->setString(PROP_DNS2, 15, (settingsOld && settingsOld->existsSetting(PROP_DNS2) ? settingsOld->getString(PROP_DNS2) : ""));

        wlog->notice(F("Static IP enabled: %d; IP: '%s'; Subnet mask: '%s'; Gateway: '%s'; DNS1: %s; DNS2: %s"),
                        isStaticIpEnabled(), getStaticIp(), getSubnetMask(), getGateway(), getDns1(), getDns2());

		settings->reallyReadSettings = false;
		if (settings->getSettingsApplicationIsCurrent()){
			if (!settings->getSettingsNetworkIsCurrent()){
				wlog->notice(F("OldNetworkSettings/CurrentAppSetting, setting CurrentAddress to %d"), this->settingsOld->getCurrentAddress());
				this->settings->setCurrentAddress(this->settingsOld->getCurrentAddress());
				this->deleteSettingsOld();
			} else {
				wlog->notice(F("CurrentNetworkSettings/CurrentAppSetting"));
			}
			settings->reallyReadSettings=true;
		}
		bool settingsStored = (settings->existsSettingsNetwork() || (settingsOld && settingsOld->existsSettingsNetwork()));
		if (settingsStored) {

			wlog->notice(F("SettingsStored!"));

			if (networkStrings.available() && !strlen(getMqttTopic())) {
				this->mqttBaseTopic->setString(this->getClientName(true).c_str());
			}
#ifndef MINIMAL
			if ((isSupportingMqtt()) && (this->mqttClient != nullptr)) {
				this->disconnectMqtt();
			}
#endif
			settingsStored = ((strcmp(getSsid(), "") != 0)
					&& (((isSupportingMqtt()) && (strcmp(getMqttServer(), "") != 0) && (strcmp(getMqttPort(), "") != 0)) || (isSupportingWebThing())));
			if (settingsStored) {
				wlog->notice(F("Settings loaded successfully:"));
			} else {
				wlog->notice(F("Settings are not complete:"));
			}
			wlog->notice(F("SSID: '%s'; MQTT enabled: %d; MQTT server: '%s'; MQTT port: %s; WebThings enabled: %d"),
								getSsid(), isSupportingMqtt(), getMqttServer(), getMqttPort(), isSupportingWebThing());
		}

		settingsFlash.end();
        loadBssid();
        wifiPasswordReady = WWifiPassword::load(getSsid(), settings->getString(PROP_PASSWORD), extendedWifiPassword);
		return settingsStored;
	}



#ifndef MINIMAL
	/* 
	 * called every loop()
	 */

	void handleDevicesChangedPropertiesMQTT() {
		if (!isMqttConnected()) return;
		if (!isSupportingMqttSingleValues()) return;
		WDevice *device = this->firstDevice;
		while (device != nullptr) {
			if (device->isVisible(MQTT) and device->isMqttSendChangedValues()) {
				WProperty* property = device->firstProperty;
				while (property != nullptr) {
					if (property->isVisible(MQTT) && property->isChanged() && !property->isNull()) {
                        String formatted;
                        const char* value = property->mqttValue(formatted);
                        const String stat_topic = String(getMqttTopic()) + "/" + MQTT_STAT + "/things/" + device->getId() + "/properties/" + property->getId();
                        if (value) {
                            property->setUnChanged();
                            if (!publishMqtt(stat_topic.c_str(), value, device->isMqttRetain()))
                                property->setChanged();
                        }

						// only one per loop() -> bye
						return;
					}
					property = property->next;
				}
			}
			device = device->next;
		}
	}
#endif
	

    void getPropertyValue(AsyncWebServerRequest* request, WProperty* property) {
        sendJson(request, [&](WJson& json) {
            json.beginObject(); property->toJsonValue(&json); json.endObject();
        });
        property->setRequested(true);
    }

/* can be tested with:
   curl -H 'Content-Type: application/json' -X PUT -d '{"targetTemperature":24.5}' http://10.10.200.113/things/thermostat/properties/targetTemperature
 */
    void setPropertyValue(AsyncWebServerRequest* request, WDevice* device, WProperty* expected = nullptr) {
        HttpBody* body = static_cast<HttpBody*>(request->_tempObject);
        // The parser consumes C strings. A raw NUL must not turn a malformed
        // body into a valid command followed by silently discarded bytes.
        if (!body || body->received != body->capacity || memchr(body->data, 0, body->received)) {
            request->send(400);
            return;
        }
        WJsonParser parser;
        WProperty* property = parser.parse(body->data, device, expected);
        if (!parser.isValid()) { request->send(400, APPLICATION_JSON, "{\"error\":\"Invalid properties\"}"); return; }
        sendJson(request, [&](WJson& json) {
            json.beginObject();
            if (property) property->toJsonValue(&json);
            json.endObject();
        });
    }

	WDevice* getDeviceById(const char* deviceId) {
		WDevice *device = this->firstDevice;
		while (device != nullptr) {
			if (strcmp(device->getId(), deviceId) == 0) {
				return device;
			}
			device = device->next;
		}
		return nullptr;
	}

    void sendDevicesStructure(AsyncWebServerRequest* request) const {
        sendJson(request, [&](WJson& json) {
            json.beginArray();
            for (WDevice* device = firstDevice; device; device = device->next)
                if (device->isVisible(WEBTHING)) device->toJsonStructure(&json, URI_THINGS, WEBTHING);
            json.endArray();
        });
    }

    static void sendDeviceStructure(AsyncWebServerRequest* request, WDevice* device) {
        sendJson(request, [&](WJson& json) { device->toJsonStructure(&json, URI_THINGS, WEBTHING); });
    }

    void sendDeviceValues(AsyncWebServerRequest* request, WDevice* device) {
        sendJson(request, [&](WJson& json) {
            json.beginObject();
            if (device->isMainDevice()) {
                json.propertyString(PROP_IDX, getIdx());
                json.propertyString("ip", getDeviceIp().toString().c_str());
                json.propertyString("firmware", firmwareVersion.c_str());
            }
            device->toJsonValues(&json, WEBTHING);
            json.endObject();
        });
    }

	bool checkAndLogWebAccess(AsyncWebServerRequest *request){
		if (!request->url().startsWith(URI_THINGS)){
			//avoid crash on webthings parallel requests
			wlog->notice(F("Serving: '%s' method %s to %s, maxFree: %d"), request->url().c_str(), request->methodToString(),
			request->client()->remoteIP().toString().c_str(), ESP.getMaxFreeBlockSize());
		}
        // Segmented HTML tolerates fragmentation; JSON still needs a contiguous buffer.
        const String& url = request->url();
        const bool flash = url == URI_CSS || url == URI_JS || url == URI_FAVICON
#ifndef MINIMAL
            || url.equals(F("/program.js")) || url.equals(F("/home.js")) || url.equals(F("/weblog.js"))
#endif
            ;
        const size_t contiguous = url.startsWith(URI_THINGS) ? 5120U : 1024U;
        const size_t total = flash ? 1024U : 5120U;
        if ((ESP.getMaxFreeBlockSize() < contiguous || ESP.getFreeHeap() < total) && !url.equals(URI_RESET)){
			request->send(503, "text/plain", "Device busy. Close Live WebLog or another device tab and reload this page.");
			return false;
		}
		return true;
	}


};


static void staticHandleOnRoot(AsyncWebServerRequest *request){
	wnetwork->handleOnRoot(request);
}

static void staticHandleOnPostFirmware(AsyncWebServerRequest *request){
	wnetwork->handleHttpFirmwareUpdateFinished(request);
}

static void staticHandleOnPostUploadFirmware(AsyncWebServerRequest *request, const String& filename, size_t index, uint8_t *data, size_t len, bool final){
	wnetwork->handleHttpFirmwareUpdateProgress(request, filename, index, data, len, final);
}

static void staticHandleOnPutThings(AsyncWebServerRequest *request){
    if (!httpResponseStarted(request)) wnetwork->handleOnThings(request);
    wnetwork->handlePutBodyDone(request);
}

static void staticHandleOnPutBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total){
	wnetwork->handlePutBody(request, data, len, index, total);
}

static void staticHandleOnNotFound(AsyncWebServerRequest *request){
	wnetwork->handleUnknown(request);
}


static void initStatic(){
	webServer = new AsyncWebServer(httpPort);
	webServer->onNotFound(staticHandleOnNotFound);
	webServer->on(URI_FIRMWARE, HTTP_POST,staticHandleOnPostFirmware, staticHandleOnPostUploadFirmware);
	webServer->on(AsyncURIMatcher::prefix(URI_THINGS), HTTP_PUT, staticHandleOnPutThings, nullptr, staticHandleOnPutBody);

	wnetwork->initWebserverInitHooks(webServer);

	webServer->on(AsyncURIMatcher::all(), HTTP_GET | HTTP_POST, staticHandleOnRoot);

	webServer->begin();
}

#endif
