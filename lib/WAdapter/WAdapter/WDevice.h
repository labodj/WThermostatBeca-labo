#ifndef W_DEVICE_H
#define W_DEVICE_H

#include <new>
#include "WArguments.h"
#include "WProperty.h"
#include "WLevelProperty.h"
#include "WOnOffProperty.h"
#include "WStringProperty.h"
#include "WIntegerProperty.h"
#include "WLevelIntProperty.h"
#include "WLongProperty.h"
#include "WTemperatureProperty.h"
#include "WTargetTemperatureProperty.h"
#include "WColorProperty.h"
#include "WLed.h"
#include "WPage.h"

const char* DEVICE_TYPE_ON_OFF_SWITCH PROGMEM = "OnOffSwitch";
const char* DEVICE_TYPE_LIGHT PROGMEM = "Light";
const char* DEVICE_TYPE_TEMPERATURE_SENSOR PROGMEM = "TemperatureSensor";
const char* DEVICE_TYPE_THERMOSTAT PROGMEM = "Thermostat";
const char* DEVICE_TYPE_LOG PROGMEM = "Log";
const char* DEVICE_TYPE_TEXT_DISPLAY PROGMEM = "TextDisplay";
const char* DEVICE_TYPE_NETWORK PROGMEM = "Network";

const char * STR_NAME PROGMEM = "name";
const char * STR_THINGS PROGMEM = "/things/";
const char * STR_LINKS PROGMEM = "links";
const char * STR_REL PROGMEM = "rel";
const char * STR_HREF PROGMEM = "href";
const char * STR_CONTEXT PROGMEM = "@context";
const char * STR_IOTDOTMOZILLA PROGMEM = "https://iot.mozilla.org/schemas";
const char * STR_TITLE PROGMEM = "title";
const char * STR_TYPE PROGMEM = "@type";
const char * STR_PROPERTIES PROGMEM = "properties";

const char * URI_SEP PROGMEM = "/";

class WNetwork;

class WDevice : public WWritePolicy {
public:
	WDevice(const WDevice&) = delete;
	WDevice& operator=(const WDevice&) = delete;
	WDevice(WNetwork* network, const char* id, const char* name, const char* rootname, const char* type)
        : WDevice(network, id, WTextTitle(name), rootname, WDeviceType(type)) {}

    WDevice(WNetwork* network, const char* id, WTextTitle name, const char* rootname, WDeviceType type) {
		this->network = network;
		this->id = id;
		this->name = name.value;
		this->fullname = rootname ? makeFullName(rootname, name.value) : nullptr;
		this->type = type.value;
		this->visibility = ALL;
		this->providingConfigPage = true;
		this->configNeedsReboot = true;
		this->mainDevice = true;
		this->lastStateNotify = 0;
		this->stateNotifyInterval = 300000;
		this->mqttRetain = false;
		this->mqttSendChangedValues = false;
	}

    // Built-in devices use the network ID once it becomes available, even after
    // a failed settings read. Only WebThings requests need the combined name.
    template<class Network>
    WDevice(Network* owner, const char* id, const char* name, const char* type)
        : WDevice(owner, id, name, nullptr, type) {
        rootGetter = [](WNetwork* n) { return static_cast<Network*>(n)->getIdx(); };
    }

	virtual ~WDevice() {
		delete[] fullname;
	}

	const char* getId() {
		return id;
	}

	const char* getName() {
		return name;
	}


	const char* getFullName() {
		if (!fullname && rootGetter && network) {
            const char* root = rootGetter(network);
            if (root && *root) fullname = makeFullName(root, name);
        }
        return fullname ? fullname : name;
	}

	const char* getType() {
		return type;
	}

	void addProperty(WProperty* property) {
		property->setDeviceNotification(std::bind(&WDevice::onPropertyChange, this));
		if (lastProperty == nullptr) {
			firstProperty = property;
			lastProperty = property;
		} else {
			lastProperty->next = property;
			lastProperty = property;
		}
	}

	void addPage(WPage *Page) {
		if (lastPage == nullptr) {
			firstPage = Page;
			lastPage = Page;
		} else {
			lastPage->next = Page;
			lastPage = Page;
		}
	}

	void addPin(WPin* pin) {
		if (lastPin == nullptr) {
			firstPin = pin;
			lastPin = pin;
		} else {
			lastPin->next = pin;
			lastPin = pin;
		}
	}

	WProperty* getPropertyById(const char* propertyId) {
		WProperty* property = this->firstProperty;
		while (property != nullptr) {
			if (strcmp(property->getId(), propertyId) == 0) {
				return property;
			}
			property = property->next;
		}
		return nullptr;
	}

	virtual void toJsonValues(WJson* json, WPropertyVisibility visibility) {
		WProperty* property = this->firstProperty;
		while (property != nullptr) {
			if (property->isVisible(visibility)) {
				property->toJsonValue(json);
			}
			property = property->next;
		}
	}

	virtual void toJsonStructure(WJson* json, const char* deviceHRef, WPropertyVisibility visibility) {
		json->beginObject();
		const char* fullName = getFullName();
		json->propertyString(STR_NAME, fullName);
		String href((String)deviceHRef+URI_SEP+this->getId());
		json->propertyString(STR_CONTEXT, STR_IOTDOTMOZILLA);
		json->propertyString(STR_TITLE, fullName);
		//type
		json->beginArray(STR_TYPE);
		json->string(getType());
		json->endArray();
		//properties
		json->beginObject(STR_PROPERTIES);
		WProperty* property = this->firstProperty;
		while (property != nullptr) {
			if (property->isVisible(visibility)) {
				property->toJsonStructure(json, property->getId(), href.c_str());
			}
			property = property->next;
		}
		json->endObject();

		/*
		json->beginArray(STR_LINKS);
		json->beginObject();
		json->propertyString(STR_REL, STR_PROPERTIES);
		json->propertyString(STR_HREF, href.c_str(), URI_SEP, STR_PROPERTIES);
		json->endObject();
		json->endArray();
		*/
	
		json->endObject();
	}

    virtual void loop(unsigned long now) {
    	if (statusLed != nullptr) {
    		statusLed->loop(now);
    	}
    	WPin* pin = this->firstPin;
    	while (pin != nullptr) {
    		pin->loop(now);
    		pin = pin->next;
    	}
    }

#ifndef MINIMAL
    virtual void printHomeControls(WCheckedPrint*) {}
    virtual bool submitHomeControl(AsyncWebServerRequest*) { return false; }
#endif

    virtual bool isProvidingConfigPage() {
    	return providingConfigPage;
    }
    virtual bool isConfigNeedsReboot() {
    	return configNeedsReboot;
    }

    virtual void printConfigPage(AsyncWebServerRequest *request, WCheckedPrint* page) {

    }

    virtual void saveConfigPage(AsyncWebServerRequest *request) {

    }

    virtual void bindWebServerCalls(AsyncWebServer* webServer) {

    }

    virtual void handleUnknownMqttCallback(const String&, const String&, const String&, unsigned int) {}

    virtual WLed* getStatusLed() {
    	return this->statusLed;
    }

    virtual bool isDeviceStateComplete() {
        return true;
    }

    // A controller can accept another command while a preceding report is in flight.
    virtual bool acceptsCommands() {
        return isDeviceStateComplete();
    }

    virtual void on() {

    }

    virtual bool off() {
		return true;
    }

    virtual bool areAllPropertiesRequested() {
    	WProperty* property = this->firstProperty;
    	while (property != nullptr) {
    		if (!property->isRequested()) {
    			return false;
    		}
    		property = property->next;
    	}
    	return true;
    }

	
	virtual void sendLog(int level, const char * message) {
	}

    /*WebSocketsServer* getWebSocket() {
    	return webSocket;
    }

    void setWebSocket(WebSocketsServer* webSocket) {
    	this->webSocket = webSocket;
    }*/

    WPropertyVisibility getVisibility() {
    	return visibility;
    }

	void setVisibility(WPropertyVisibility visibility) {
		this->visibility = visibility;
	}

	bool isVisible(WPropertyVisibility visibility) {
		return ((this->visibility == ALL) || (this->visibility == visibility));
	}

	bool isMainDevice() {
		return mainDevice;
	}
	void setMqttRetain(bool val){
		this->mqttRetain = val;
	}
	bool isMqttRetain(){
		return this->mqttRetain;
	}
	void setMqttSendChangedValues(bool val){
		this->mqttSendChangedValues = val;
	}
	bool isMqttSendChangedValues(){
		return this->mqttSendChangedValues;
	}

	virtual bool hasInfoPage() {
		return false;
	}
	virtual void printInfoPage(WCheckedPrint* page) {
	}

	virtual void webserverInitHook(AsyncWebServer *webServer) {
		return;
	}
	virtual void webserverDeinitHook(AsyncWebServer *webServer) {
		return;
	}

    WDevice* next = nullptr;
	WProperty* firstProperty = nullptr;
	WProperty* lastProperty = nullptr;
	WPage* firstPage= nullptr;
	WPage* lastPage= nullptr;
    WPin* firstPin = nullptr;
    WPin* lastPin = nullptr;
    unsigned long lastStateNotify;
    unsigned int stateNotifyInterval;
protected:
    WNetwork* network;
    WLed* statusLed = nullptr;
    bool providingConfigPage;
	bool configNeedsReboot;
    bool mainDevice;
    WPropertyVisibility visibility;
	bool mqttRetain;
	bool mqttSendChangedValues;

#ifndef MINIMAL
public:
    bool stateRetryPending = false;
    bool propertyReplyPending = false;
    uint32_t lastStateFailure = 0;
#endif

private:
	const char* id;
	const char* name;
    static char* makeFullName(const char* root, const char* name) {
        const size_t size = strlen(root) + strlen(name) + 2;
        char* value = new (std::nothrow) char[size];
        if (value) snprintf_P(value, size, "%s_%s", root, name);
        return value;
    }

    const char* (*rootGetter)(WNetwork*) = nullptr;
	char* fullname;
	const char* type;

	void onPropertyChange() {
		this->lastStateNotify = 0;
	}

};

#endif
