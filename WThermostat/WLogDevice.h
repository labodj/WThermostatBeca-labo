#ifndef LOGDEVICE_H
#define	LOGDEVICE_H

#include "Arduino.h"
#include <ESP8266WiFi.h>
#include <EEPROM.h>
#include "../lib/WAdapter/WAdapter/WDevice.h"

const char* ID_LOGDEVICE PROGMEM = "logging";
const char* NAME_LOGDEVICE PROGMEM = "Logging";

const char* PROP_LOGLEVELBYTE PROGMEM = "logLevelByte";
const char* PROP_LOGLEVEL PROGMEM = "logLevel";
const char* TITL_LOGLEVEL PROGMEM = "logLevel";
const char* PROP_LOGLEVELWEB PROGMEM = "logLevelWeb";
const char* PROP_LOGLEVELWEBBYTE PROGMEM = "logLevelWebByte";

const char* PROP_LOGRES1 PROGMEM = "logres1";

const char* ID_PAGE_LIVEWEBLOG PROGMEM = "weblog";
const char* TITLE_PAGE_LIVEWEBLOG PROGMEM = "Live WebLog";

// Array indices are stored in the settings image. Names are MQTT values.
static constexpr char LOG_LEVEL_NAMES[][8] = {
    "silent", "fatal", "error", "warning", "notice", "trace", "verbose"
};
static_assert(sizeof LOG_LEVEL_NAMES / sizeof LOG_LEVEL_NAMES[0] == LOG_LEVEL_VERBOSE + 1);

const char* URI_WSLOG PROGMEM = "/wslog";

// EasyPrivacy classifies /weblog.js? as analytics, even for this local panel.
static const char HTTP_WEBLOG[] PROGMEM =
    R"(<label><input type="checkbox" id="pauseLog"> Pause display (new messages are skipped)</label>)"
    R"(<label>Live device log<textarea readonly id="t1" rows="18" placeholder="Waiting for the live log script to load."></textarea></label>)"
    R"(<p><a href="/logging">Configure logging</a>. Verbose shows new MCU reports, including repeats.</p>)"
    R"(<form action="/thermostat_reinit" method="get"><button type="submit">Resync thermostat</button></form>)"
    "<script defer src='/therm-live.js?v=" VERSION "'></script>";

AsyncWebSocket wslog(URI_WSLOG);

class WLogDevice: public WDevice {
public:

    WLogDevice(WNetwork* network) 
        : WDevice(network, ID_LOGDEVICE, NAME_LOGDEVICE, DEVICE_TYPE_LOG) {
		
		this->providingConfigPage = true;
		this->configNeedsReboot = false;
		this->mainDevice = false;
		this->visibility = MQTT;

		/* properties */

		if (network->getSettingsOld()){
			if (network->getSettingsOld()->getNetworkSettingsVersion()==NETWORKSETTINGS_PRE_FAS114){
				network->log()->notice(F("Reading WLogSettings PRE_FAS114"));
				network->getSettingsOld()->setByte(PROP_LOGLEVELBYTE, LOG_LEVEL_WARNING);
			} else if (network->getSettingsOld()->getApplicationSettingsVersion()==network->getSettingsOld()->getApplicationSettingsCurrent()-1){
				network->log()->notice(F("Reading WLogSettings FLAG_OPTIONS_APPLICATION -1"));
				network->getSettingsOld()->setByte(PROP_LOGLEVELBYTE, LOG_LEVEL_WARNING);
			}
		}

		logLevelByte=nullptr;
		logLevelWebByte=nullptr;
		this->logLevelByte = network->getSettings()->setByte(PROP_LOGLEVELBYTE,
			(network->getSettingsOld() && network->getSettingsOld()->existsSetting(PROP_LOGLEVELBYTE) ? network->getSettingsOld()->getByte(PROP_LOGLEVELBYTE) : LOG_LEVEL_WARNING));
		this->logLevelByte->setVisibility(NONE);
    	this->addProperty(logLevelByte);
		setlogLevelByte(constrain(getlogLevelByte(),LOG_LEVEL_SILENT, LOG_LEVEL_VERBOSE ));

		this->logLevelWebByte = network->getSettings()->setByte(PROP_LOGLEVELWEBBYTE,
			(network->getSettingsOld() && network->getSettingsOld()->existsSetting(PROP_LOGLEVELWEBBYTE) ? network->getSettingsOld()->getByte(PROP_LOGLEVELWEBBYTE) : LOG_LEVEL_TRACE));
        setlogLevelWebByte(constrain(getlogLevelWebByte(), LOG_LEVEL_SILENT, LOG_LEVEL_VERBOSE));
        logLevel = new WProperty(PROP_LOGLEVEL, TITL_LOGLEVEL, STRING, 8);
        logLevelWeb = new WProperty(PROP_LOGLEVELWEB, TITL_LOGLEVEL, STRING, 8);
        for (auto* property : {logLevel, logLevelWeb}) {
            property->setAtType(property->getId());
            for (const char* name : LOG_LEVEL_NAMES) property->addEnumString(name);
            property->setVisibility(MQTT);
            addProperty(property);
        }

		// One fixed-width field preserves the four reserved logging bytes.
		network->getSettings()->setUnsignedLong(PROP_LOGRES1, UINT32_MAX);

		// first apply stored Byte value from EEPROM
		this->setlogLevelMqtt(getlogLevelByte());
		this->setlogLevelWeb(getlogLevelWebByte());
		// then set Handler, because now logLevelByte follows String logLevel
		this->logLevel->setOnChange(std::bind(&WLogDevice::onlogLevelMqttChange, this, std::placeholders::_1));
		this->logLevelWeb->setOnChange(std::bind(&WLogDevice::onlogLevelWebChange, this, std::placeholders::_1));

        // Follow stored bytes too, so a failed form save restores active logging filters.
        this->logLevelByte->setOnChange([this](WProperty*) {
            setlogLevelMqtt(getlogLevelByte()); setMinLogLevel();
        });
        this->logLevelWebByte->setOnChange([this](WProperty*) {
            setlogLevelWeb(getlogLevelWebByte()); setMinLogLevel();
        });

        WPage* weblogPage = new WPage(ID_PAGE_LIVEWEBLOG, TITLE_PAGE_LIVEWEBLOG);
        weblogPage->setPrintPage([this](AsyncWebServerRequest*, WCheckedPrint* page) {
            this->network->log()->notice(PSTR("weblog"));
            page->print(FPSTR(HTTP_WEBLOG));
            page->print(FPSTR(HTTP_HOME_BUTTON));
        });
        this->addPage(weblogPage);
    }

    void printConfigPage(AsyncWebServerRequest*, WCheckedPrint* page) override {
        page->format(HTTP_CONFIG_PAGE_BEGIN, getId(), network->getCsrfToken());
        const auto channel = [page](const char* label, const char* field, byte selected) {
            static const char labels[][20] PROGMEM = {
                "Logging Disabled", "Fatal Messages", "Error Messages", "Warning Messages",
                "Notice Messages", "Trace Messages", "Verbose Messages"
            };
            page->format(HTTP_COMBOBOX_BEGIN, label, field);
            byte index = 0;
            for (const char* text : labels) {
                const char value[] = {static_cast<char>('0' + index), 0};
                page->format(HTTP_COMBOBOX_ITEM, value, index == selected ? HTTP_SELECTED : "", text);
                ++index;
            }
            page->format(HTTP_COMBOBOX_END);
        };
        channel(PSTR("MQTT Log Mode:"), "lm", getlogLevelByte());
        channel(PSTR("Web Log Mode:"), "lw", getlogLevelWebByte());
        page->format(HTTP_CONFIG_SAVE_BUTTON);
        page->format(HTTP_HOME_BUTTON);
    }

    void saveConfigPage(AsyncWebServerRequest* request) override {
        const String mqtt = getValueOrEmpty(request, "lm"), web = getValueOrEmpty(request, "lw");
        const auto valid = [](const String& value) {
            return value.length() == 1 && value[0] >= '0' && value[0] <= '0' + LOG_LEVEL_VERBOSE;
        };
        if (!valid(mqtt) || !valid(web)) {
            request->send(400, "text/plain", "Invalid log level");
            return;
        }
        // Byte callbacks also update the MQTT names and the effective filter.
        setlogLevelByte(static_cast<byte>(mqtt[0] - '0'));
        setlogLevelWebByte(static_cast<byte>(web[0] - '0'));
    }

    void loop(unsigned long now) override {
		wslog.cleanupClients();
        if (webClientsChanged) {
            webClientsChanged = false;
            setMinLogLevel();
        }
    }

	byte getlogLevelByte() {
		if (!logLevelByte) return LOG_LEVEL_SILENT;
		return logLevelByte->getByte();
	}
	byte getlogLevelWebByte() {
		if (!logLevelWebByte) return LOG_LEVEL_SILENT;
		return logLevelWebByte->getByte();
	}
    void setlogLevelByte(byte lm) {
        logLevelByte->setByte(lm);
        setMinLogLevel();
    }

    void setlogLevelWebByte(byte lw) {
        logLevelWebByte->setByte(lw);
        setMinLogLevel();
    }

    void setMinLogLevel() {
        const int mqtt = getlogLevelByte();
        const int web = wslog.count() ? getlogLevelWebByte() : LOG_LEVEL_SILENT;
        network->log()->setLevelNetwork(mqtt > web ? mqtt : web);
    }

    static byte levelFor(WProperty* property) {
        for (byte level = 1; level <= LOG_LEVEL_VERBOSE; ++level)
            if (property->equalsString(LOG_LEVEL_NAMES[level])) return level;
        return LOG_LEVEL_SILENT;
    }

    void onlogLevelMqttChange(WProperty* property) { setlogLevelByte(levelFor(property)); }
    void onlogLevelWebChange(WProperty* property) { setlogLevelWebByte(levelFor(property)); }

    void setlogLevelMqtt(byte lm) { logLevel->setString(logLevelByteToString(lm)); }
    void setlogLevelWeb(byte lw) { logLevelWeb->setString(logLevelByteToString(lw)); }

    static const char* logLevelByteToString(byte lm) {
        return LOG_LEVEL_NAMES[lm <= LOG_LEVEL_VERBOSE ? lm : LOG_LEVEL_SILENT];
    }

    void sendLog(int level, const char* message) override {
        // Preserve the HTTP reserve when a browser is slow to drain its queue.
        if (level <= getlogLevelWebByte() && wslog.count() &&
            ESP.getMaxFreeBlockSize() >= 8192U && wslog.availableForWriteAll()) {
            wslog.printfAll(PSTR("%s: %s"), logLevelByteToString(level), message);
        }
        if (level <= getlogLevelByte() && network->isMqttConnected()) {
            const char* base = network->getMqttTopic();
            String topic, payload;
            if (base && *base && topic.concat(base) && topic.concat(F("/tele/log")) &&
                payload.concat(logLevelByteToString(level)) && payload.concat(": ") && payload.concat(message))
                network->publishMqtt(topic.c_str(), payload.c_str());
        }
    }

    void wsOnEvent(AsyncWebSocket*, AsyncWebSocketClient* client, AwsEventType type, void*, uint8_t*, size_t) {
        // The disconnect callback runs during client destruction. Count clients in loop().
        if (type == WS_EVT_CONNECT || type == WS_EVT_DISCONNECT) webClientsChanged = true;
        // Incoming heartbeat data already refreshes activity in AsyncWebSocket.
        if (type != WS_EVT_CONNECT || !client || client->status() != WS_CONNECTED || !client->canSend()) return;
        // Format once on the stack, then queue one complete greeting.
        char greeting[96];
        const int length = getlogLevelWebByte() == LOG_LEVEL_SILENT
            ? snprintf_P(greeting, sizeof(greeting), PSTR("Hello WebSocket Client #%u\nWeb logging is disabled.\n"), client->id())
            : snprintf_P(greeting, sizeof(greeting), PSTR("Hello WebSocket Client #%u\nShowing %s logs and more severe messages.\n"),
                         client->id(), logLevelWeb->c_str());
        if (length > 0 && static_cast<size_t>(length) < sizeof(greeting) && client->text(greeting, length))
            client->ping();
    }

void webserverInitHook(AsyncWebServer *webServer) override {
    wslog.addMiddleware([this](AsyncWebServerRequest* request, const ArMiddlewareNext& next) {
        if (network->authorize(request)) next();
    });
	wslog.onEvent([this](AsyncWebSocket * server, AsyncWebSocketClient * client, AwsEventType type, void * arg, uint8_t *data, size_t len){
		this->wsOnEvent(server, client, type, arg, data, len);
	});
    // The global WebSocket outlives each server instance.
	webServer->addHandler(wslog);
}
void webserverDeinitHook(AsyncWebServer *webServer) override {
	wslog.closeAll();
}

private:
    bool webClientsChanged = false;
	WProperty* logLevel;
	WProperty* logLevelByte;
	WProperty* logLevelWeb;
	WProperty* logLevelWebByte;

};


#endif
