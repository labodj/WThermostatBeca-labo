#ifndef BECAMCU_H
#define	BECAMCU_H 

#include <initializer_list>
#include <utility>
#include "Arduino.h"
#include <ESP8266WiFi.h>
#include <EEPROM.h>
#include "../lib/WAdapter/WAdapter/WDevice.h"
#include "../lib/WAdapter/WAdapter/WHeatingCoolingProperty.h"
#include "../lib/WAdapter/WAdapter/WPage.h"
#include "WClock.h"
#include "WMcuWrites.h"
#include "WPanelReports.h"
#include "WSchedule.h"

const static char HTTP_CONFIG_SCHTAB_HEAD[]         PROGMEM = R"=====(
	<input type="hidden" name="baseline" value="%s"><div class="schedules" data-day="%d" data-minute="%d" data-offset="%u" data-min="%u" data-max="%s">
)=====";
const static char HTTP_CONFIG_SCHTAB_TD[]         PROGMEM = R"=====(
	<label>Time<input type="time" name="%c%ch" value="%s" required></label>
	<label>Temperature (&deg;C)<input type="number" name="%c%ct" min="%s" max="%s" step="%s" value="%s" required></label>
)=====";
const static char HTTP_CONFIG_SCHTAB_FOOT[]         PROGMEM = R"=====(
	</div><script defer src="/program.js?d4-%s"></script>
)=====";

// see https://www.home-assistant.io/docs/mqtt/discovery/ 
// and https://www.home-assistant.io/integrations/climate.mqtt/
// LWT = Last Will & Testament
static const char DISCOVERY_CLIMATE[] PROGMEM = R"=====(
{
"name":null,
"unique_id": "%s",
"o":{"name":"WThermostatBeca","sw":"%s","url":"https://github.com/labodj/WThermostatBeca-labo"},
"dev":{"ids":["%s"],"name":"%s","mdl":"%s","sw":"%s","mf":"WThermostatBeca","cu":"http://%s/config/"},
"~": "%s",
)=====";
static const char DISCOVERY_CLIMATE_STATE[] PROGMEM = R"=====("act_t":"~/stat/things/thermostat/properties",
"act_tpl":"{{value_json.action}}",
"mode_cmd_t":"~/cmnd/things/thermostat/properties/mode",
"mode_stat_t":"~/stat/things/thermostat/properties",
"mode_stat_tpl":"{{value_json.mode}}",
"temp_cmd_t":"~/cmnd/things/thermostat/properties/targetTemperature",
"temp_stat_t":"~/stat/things/thermostat/properties",
"temp_stat_tpl":"{{value_json.targetTemperature}}",
"curr_temp_t":"~/stat/things/thermostat/properties",
"curr_temp_tpl":"{{value_json.temperature}}",
"pr_mode_cmd_t":"~/cmnd/things/thermostat/properties/preset",
"pr_mode_stat_t":"~/stat/things/thermostat/properties",
"pr_mode_val_tpl":"{{value_json.preset}}",
)=====";
static const char DISCOVERY_HEAT[] PROGMEM = R"=====("pr_modes":["away"],
"min_temp":5,
"max_temp":35,
"temperature_unit":"C",
"precision":%s,
"temp_step":%s,
"modes":["heat","auto","off"]
}
)=====";
static const char DISCOVERY_FAN_COIL[] PROGMEM = R"=====("fan_mode_cmd_t":"~/cmnd/things/thermostat/properties/fanMode",
"fan_mode_stat_t":"~/stat/things/thermostat/properties",
"fan_mode_stat_tpl":"{{value_json.fanMode}}",
"fan_modes":["auto","low","medium","high"],
"pr_modes":["away", "scheduler"],
"min_temp":10,
"max_temp":35,
"temperature_unit":"C",
"precision":%s,
"temp_step":%s,
"modes":["heat","cool","fan_only","off"]
}
)=====";
static const char DISCOVERY_ENTITY[] PROGMEM = R"=====({
"name":"%s",
"unique_id":"%s",
"o":{"name":"WThermostatBeca","sw":"%s","url":"https://github.com/labodj/WThermostatBeca-labo"},
"dev":{"ids":["%s"]},
"~":"%s",
)=====";
static const char DISCOVERY_MCU_AVAILABLE[] PROGMEM = R"=====("avty_mode":"all",
"avty":[{"topic":"~/tele/LWT","pl_avail":"Online","pl_not_avail":"Offline"},
        {"topic":"~/tele/mcu","pl_avail":"Online","pl_not_avail":"Offline"}],
)=====";
static const char DISCOVERY_WIFI_AVAILABLE[] PROGMEM = R"=====("avty_t":"~/tele/LWT","pl_avail":"Online","pl_not_avail":"Offline",
)=====";
static constexpr char DISCOVERY_LOCK_ICON[] PROGMEM = "\"icon\":\"mdi:lock\",";
static constexpr char DISCOVERY_CONFIG[] PROGMEM = "\"entity_category\":\"config\",";
static const char DISCOVERY_SWITCH[] PROGMEM = R"=====("cmd_t":"~/cmnd/things/thermostat/properties/%s",
"stat_t":"~/stat/things/thermostat/properties",
"val_tpl":"{{value_json.%s | lower}}",
"pl_on":"true","pl_off":"false"
})=====";
static const char DISCOVERY_SENSOR[] PROGMEM = R"=====("device_class":"temperature",
"state_class":"measurement",
"stat_t":"~/stat/things/thermostat/properties",
"val_tpl":"{{value_json.temperature}}",
"unit_of_measurement":"°C"
})=====";
static const char DISCOVERY_SENSORFLOOR[] PROGMEM = R"=====("device_class":"temperature",
"state_class":"measurement",
"stat_t":"~/stat/things/thermostat/properties",
"val_tpl":"{{value_json.floorTemperature}}",
"unit_of_measurement":"°C"
})=====";
static const char DISCOVERY_SENSORRSSI[] PROGMEM = R"=====("device_class":"signal_strength",
"state_class":"measurement",
"entity_category":"diagnostic",
"stat_t":"~/stat/things/network/properties",
"val_tpl":"{{value_json.rssi}}",
"unit_of_measurement":"dBm"
})=====";
static const char DISCOVERY_SENSORIP[] PROGMEM = R"=====("entity_category":"diagnostic",
"stat_t":"~/stat/things/network/properties",
"val_tpl":"{{value_json.ip}}",
"icon":"mdi:ip-network"
})=====";
static const char DISCOVERY_DIAGNOSTIC[] PROGMEM = R"=====("entity_category":"diagnostic","enabled_by_default":false,
)=====";
static const char DISCOVERY_MCU[] PROGMEM = R"=====("device_class":"connectivity",
"stat_t":"~/tele/mcu","pl_on":"Online","pl_off":"Offline"})=====";
static const char DISCOVERY_RESET[] PROGMEM = R"=====("stat_t":"~/stat/things/network/properties",
"val_tpl":"{{value_json.resetReason}}"})=====";
static const char DISCOVERY_HEAP[] PROGMEM = R"=====("stat_t":"~/stat/things/network/properties",
"val_tpl":"{{value_json.freeHeap}}","device_class":"data_size","state_class":"measurement","unit_of_measurement":"B"})=====";

#define COUNT_DEVICE_MODELS 2
#define MODEL_BHT_002_GBLW 0
#define MODEL_BAC_002_ALW 1
#define HEARTBEAT_INTERVAL 10000
#define MINIMUM_INTERVAL 2000
#define STATE_COMPLETE 6
#define PIN_STATE_HEATING_RELAY 5
#define PIN_STATE_COOLING_RELAY 4
// tuya doc says local time seconds is from 0 to 15 but this seems to be not right
// for beca
#define SECONDS_DIVIDER 1

const unsigned char COMMAND_START[] = {0x55, 0xAA};
const String SCHEDULES = "schedules";
const String MCUCOMMAND = "mcucommand";
const char* SCHEDULES_MODE_OFF PROGMEM = "off";
const char* SCHEDULES_MODE_AUTO PROGMEM = "auto";
// HOLD_MODE is an alias for SCHEDULE_MODE - Just Different Names/attributes
// special for HASS
const char* HOLD_STATE_MANUAL PROGMEM = "manual";
const char* HOLD_STATE_SCHEDULER PROGMEM = "scheduler";
const char* HOLD_STATE_ECO PROGMEM = "eco";
const char* HOLD_STATE_OFF PROGMEM = "off";
const char* SYSTEM_MODE_NONE PROGMEM = "none";
const char* SYSTEM_MODE_COOL PROGMEM = "cool";
const char* SYSTEM_MODE_HEAT PROGMEM = "heat";
const char* SYSTEM_MODE_FAN PROGMEM = "fan_only";
const char* STATE_OFF PROGMEM = "off";
const char* STATE_HEATING PROGMEM = "heating";
const char* STATE_COOLING PROGMEM = "cooling";
const char* STATE_FAN PROGMEM = "fan";
const char* FAN_MODE_NONE PROGMEM = "none";
const char* FAN_MODE_AUTO PROGMEM = "auto";
const char* FAN_MODE_LOW  PROGMEM = "low";
const char* FAN_MODE_MEDIUM  PROGMEM = "medium";
const char* FAN_MODE_HIGH PROGMEM = "high";
const char* MODE_OFF  PROGMEM = "off";
const char* MODE_AUTO PROGMEM = "auto";
const char* MODE_HEAT PROGMEM = "heat";
const char* MODE_COOL PROGMEM = "cool";
const char* MODE_FAN  PROGMEM = "fan_only";
const char* PRESET_NONE PROGMEM = "none";
const char* PRESET_AWAY PROGMEM = "away";
const char* PRESET_SCHEDULER PROGMEM = "scheduler";
const char* ACTION_OFF  PROGMEM = "off";
const char* ACTION_COOLING  PROGMEM = "cooling";
const char* ACTION_HEATING  PROGMEM = "heating";
const char* ACTION_IDLE  PROGMEM = "idle";
const char* ACTION_FAN PROGMEM = "fan";

const char* ID_THERMOSTAT PROGMEM = "thermostat";
const char* NAME_THERMOSTAT PROGMEM = "Thermostat";

const char* PROP_BECABITS1 PROGMEM = "becabits1";
const char* PROP_BECABITS2 PROGMEM = "becabits2";
const char* PROP_THERMOSTATMODEL PROGMEM = "thermostatModel";
const char* PROP_SCHEDULESDAYOFFSET PROGMEM = "schedulesDayOffset";
const char* PROP_DEADZONETEMP PROGMEM = "deadzoneTemp";
const char* PROP_BECARES1 PROGMEM = "becares1";
const char* PROP_BECARES5 PROGMEM = "becares5";
static constexpr char PROP_SWITCHBACKTOAUTO[] = "switchBackToAuto";
const char* TITL_SWITCHBACKTOAUTO PROGMEM = "switch Back from Manual to Auto at next Schedule";
const char* PROP_ACTUALTEMPERATURE PROGMEM = "temperature";
const char* TITL_ACTUALTEMPERATURE PROGMEM = "Actual";
const char* PROP_TARGETTEMPERATURE PROGMEM = "targetTemperature";
const char* TITL_TARGETTEMPERATURE PROGMEM = "Target";
const char* PROP_DEVICEON PROGMEM = "deviceOn";
const char* TITL_DEVICEON PROGMEM = "Power";
const char* PROP_SCHEDULESMODE PROGMEM = "schedulesMode";
const char* TITL_SCHEDULESMODE PROGMEM = "Schedules";
const char* PROP_HOLDSTATE PROGMEM = "holdState";
const char* PROP_ECOMODE PROGMEM = "ecoMode";
const char* TITL_ECOMODE PROGMEM = "Eco";
const char* PROP_LOCK PROGMEM = "locked";
const char* TITL_LOCK PROGMEM = "Lock";
const char* PROP_FLOORTEMPERATUR PROGMEM = "floorTemperature";
const char* TITL_FLOORTEMPERATUR PROGMEM = "Floor";
const char* PROP_SYSTEMMODE PROGMEM = "systemMode";
const char* TITL_SYSTEMMODE PROGMEM = "System Mode";
const char* PROP_FANMODE PROGMEM = "fanMode";
const char* TITL_FANMODE PROGMEM = "Fan";
const char* PROP_MODE PROGMEM = "mode";
const char* TITL_MODE PROGMEM = "Mode";
const char* PROP_PRESET PROGMEM = "preset";
const char* TITL_PRESET PROGMEM = "Preset";
const char* PROP_ACTION PROGMEM = "action";
const char* TITL_ACTION PROGMEM = "Action";
const char* PROP_STATE PROGMEM = "state";
const char* TITL_STATE PROGMEM = "State";
const char* PROP_MCUID PROGMEM = "mcuId";

const char* ATTYPE_SCHEDULESMODE PROGMEM = "ThermostatSchedulesModeProperty";
const char* ATTYPE_HOLDSTATE PROGMEM = "ThermostatHoldStateProperty";
const char* ATTYPE_MODE PROGMEM = "ThermostatModeProperty";
const char* ATTYPE_PRESET PROGMEM = "ThermostatPresetProperty";
const char* ATTYPE_FANMODE PROGMEM = "FanModeProperty";
const char* ATTYPE_ACTION PROGMEM = "ThermostatActionProperty";


const char* ID_PAGE_SCHEDULE PROGMEM = "schedules";
const char* TITLE_PAGE_SCHEDULE PROGMEM = "Configure Schedules";
const char* ID_PAGE_REINIT PROGMEM = "reinit";
const char* TITLE_PAGE_REINIT PROGMEM = "Resync thermostat";

const byte STORED_FLAG_BECA = 0x36;
const char SCHEDULES_PERIODS[] = "123456";
const char SCHEDULES_DAYS[] = "wau";

const byte BECABITS1_RELAY_HEAT    =   1;
const byte BECABITS1_RELAY_COOL    =   2;
const byte BECABITS1_TEMP_01        =   4;
const byte BECABITS1_TEMP_10        =   8;
const byte BECABITS1_SWITCHBACKOFF  =  16;
const byte BECABITS1_FLOORSENSOR    =  32;

const byte devicesWithHassAutodiscoverSupport[] = {
	MODEL_BHT_002_GBLW,
	MODEL_BAC_002_ALW
	};

//typedef 
typedef enum mcuNetworkMode : uint8_t
{
	MCU_NETWORKMODE_SMARTCONFIG = 0x00,
	MCU_NETWORKMODE_APCONFIG = 0x01,
	MCU_NETWORKMODE_NOTCONNECTED = 0x02,
	MCU_NETWORKMODE_CONNECTED = 0x03,
	MCU_NETWORKMODE_CONNECTEDCLOUD = 0x04,
	MCU_NETWORKMODE_POWERSAVE = 0x05
} mcuNetworkMode_t;

class WBecaDevice: public WDevice {
public:
    typedef std::function<bool()> THandlerFunction;
    typedef std::function<bool(const char*)> TCommandHandlerFunction;

    WBecaDevice(WNetwork* network, WClock* wClock)
        : WDevice(network, ID_THERMOSTAT, NAME_THERMOSTAT, DEVICE_TYPE_THERMOSTAT) {
		
    	this->receivingDataFromMcu = false;
    	this->schedulesChanged = false;
		this->providingConfigPage = true;
		this->currentSchedulePeriod = -1;
		this->targetTemperatureManualMode = 0.0;
    	this->wClock = wClock;
    	this->systemMode = nullptr;
		this->setMqttRetain(true);
		this->stateNotifyInterval=60000;
		this->onConfigurationRequest=nullptr;
		this->onPowerButtonOn=nullptr;
		startMcuInitialize();
		/* properties */

        if (auto* previous = network->getSettingsOld();
                previous && (previous->getNetworkSettingsVersion() == NETWORKSETTINGS_PRE_FAS114 ||
                previous->getApplicationSettingsVersion() == previous->getApplicationSettingsCurrent() - 1)) {
            previous->setByte(PROP_BECABITS1, 0x00);
            previous->setByte(PROP_BECABITS2, 0x00);
            previous->setByte(PROP_THERMOSTATMODEL, MODEL_BHT_002_GBLW);
            previous->setByte(PROP_SCHEDULESDAYOFFSET, 0);
        }

		// read beca bits 
		this->becaBits1 = network->getSettings()->setByte(PROP_BECABITS1,
			(network->getSettingsOld() && network->getSettingsOld()->existsSetting(PROP_BECABITS1) ? network->getSettingsOld()->getByte(PROP_BECABITS1) : 0x00));
        // Keep the reserved byte in its original position for both layouts.
        network->getSettings()->setByte(PROP_BECABITS2,
			(network->getSettingsOld() && network->getSettingsOld()->existsSetting(PROP_BECABITS2) ? network->getSettingsOld()->getByte(PROP_BECABITS2) : 0x00));
		// Split mqtt setting into bits - so we keep settings storage compatibility
		if (this->becaBits1->getByte() == 0xFF) this->becaBits1->setByte(BECABITS1_RELAY_HEAT); // compatibility

		this->deadzoneTemp = network->getSettings()->setByte(PROP_DEADZONETEMP, 1);
		this->deadzoneTemp->setByte(constrain(this->deadzoneTemp->getByte(), 1, 5));


		// Preserve all eight legacy bytes without allocating a property per byte.
		network->getSettings()->setUnsignedLong(PROP_BECARES1, UINT32_MAX);
		network->getSettings()->setUnsignedLong(PROP_BECARES5, UINT32_MAX);
		

		// switch back property
		this->switchBackToAuto = new WProperty(PROP_SWITCHBACKTOAUTO, TITL_SWITCHBACKTOAUTO, BOOLEAN);
		this->switchBackToAuto->setBoolean(!(this->becaBits1->getByte() & BECABITS1_SWITCHBACKOFF));
		this->switchBackToAuto->setVisibility(ALL);
		this->switchBackToAuto->setReadOnly(false);
		this->switchBackToAuto->setMqttSendChangedValues(true);
		this->switchBackToAuto->setOnChange([this](WProperty* p) { saveSettings(p->getBoolean()); });
		this->addProperty(switchBackToAuto);

        // These boot options never change during a session. Neither needs
        // a property, a callback list or an entry in the public data model.
        configureSensors(becaBits1->getByte());

    	this->actualTemperature = new WTemperatureProperty(PROP_ACTUALTEMPERATURE, TITL_ACTUALTEMPERATURE);
    	this->actualTemperature->setReadOnly(true);
		this->actualTemperature->setOnChange(std::bind(&WBecaDevice::onChangeActualTemperature, this, std::placeholders::_1));
		this->actualTemperature->setMqttSendChangedValues(true);
    	this->addProperty(actualTemperature);

	this->thermostatModel = network->getSettings()->setByte(PROP_THERMOSTATMODEL,
			(network->getSettingsOld() && network->getSettingsOld()->existsSetting(PROP_THERMOSTATMODEL) ? network->getSettingsOld()->getByte(PROP_THERMOSTATMODEL) : MODEL_BHT_002_GBLW));
    // The saved setting can change before restart. Keep the profile used to construct the live properties.
    activeThermostatModel = thermostatModel->getByte();
	this->targetTemperature = new WTargetTemperatureProperty(PROP_TARGETTEMPERATURE, TITL_TARGETTEMPERATURE,
            getThermostatModel() == MODEL_BAC_002_ALW ? 10 : 5, 35);//, 12.0, 28.0);
    	this->targetTemperature->setMultipleOf(getTemperaturePrecision());
    	this->targetTemperature->setOnChange(std::bind(&WBecaDevice::onChangeTargetTemperature, this, std::placeholders::_1));
    	//this->targetTemperature->setOnValueRequest([this](WProperty* p) {updateTargetTemperature();});
		this->targetTemperature->setMqttSendChangedValues(true);
    	this->addProperty(targetTemperature);


    	this->deviceOn = new WOnOffProperty(PROP_DEVICEON, TITL_DEVICEON);
    	this->deviceOn->setOnChange(std::bind(&WBecaDevice::deviceOnToMcu, this, std::placeholders::_1));
		this->deviceOn->setMqttSendChangedValues(true);
    	this->addProperty(deviceOn);
		
		this->schedulesMode = new WProperty(PROP_SCHEDULESMODE, TITL_SCHEDULESMODE, STRING, 4);
		this->schedulesMode->setAtType(ATTYPE_SCHEDULESMODE);
		this->schedulesMode->addEnumString(SCHEDULES_MODE_OFF);
		this->schedulesMode->addEnumString(SCHEDULES_MODE_AUTO);
		this->schedulesMode->setOnChange(std::bind(&WBecaDevice::schedulesModeToMcu, this, std::placeholders::_1));
		this->schedulesMode->setMqttSendChangedValues(true);
		this->addProperty(schedulesMode);

		this->holdState = new WProperty(PROP_HOLDSTATE, nullptr, STRING, 9);
		this->holdState->setAtType(ATTYPE_HOLDSTATE);
		this->holdState->addEnumString(HOLD_STATE_MANUAL);
		this->holdState->addEnumString(HOLD_STATE_SCHEDULER);
		this->holdState->addEnumString(HOLD_STATE_ECO);
		this->holdState->addEnumString(HOLD_STATE_OFF);
		this->holdState->setOnChange(std::bind(&WBecaDevice::holdStateToScheduleMode, this, std::placeholders::_1));
		this->holdState->setOnValueRequest(std::bind(&WBecaDevice::holdStateRequest, this, std::placeholders::_1));
		this->holdState->setMqttSendChangedValues(true);
		this->holdState->setVisibility(MQTT);
		this->addProperty(holdState);

    	this->ecoMode = new WOnOffProperty(PROP_ECOMODE, TITL_ECOMODE);
    	this->ecoMode->setOnChange(std::bind(&WBecaDevice::ecoModeToMcu, this, std::placeholders::_1));
    	this->ecoMode->setVisibility(ALL);
		this->ecoMode->setMqttSendChangedValues(true);
    	this->addProperty(ecoMode);

    	this->locked = new WOnOffProperty(PROP_LOCK, TITL_LOCK);
    	this->locked->setOnChange(std::bind(&WBecaDevice::lockedToMcu, this, std::placeholders::_1));
    	this->locked->setVisibility(ALL);
		this->locked->setMqttSendChangedValues(true);
    	this->addProperty(locked);


    	//Model
    	if (getThermostatModel() == MODEL_BHT_002_GBLW) {
            if (floorConfigured) {
				this->actualFloorTemperature = new WTemperatureProperty(PROP_FLOORTEMPERATUR, TITL_FLOORTEMPERATUR);
				this->actualFloorTemperature->setReadOnly(true);
				this->actualFloorTemperature->setVisibility(ALL);
				this->actualFloorTemperature->setMqttSendChangedValues(true);
				this->addProperty(actualFloorTemperature);
			}
    	} else if (getThermostatModel() == MODEL_BAC_002_ALW) {
            this->systemMode = new WProperty(PROP_SYSTEMMODE, TITL_SYSTEMMODE, STRING, 8);
        	this->systemMode->setAtType(ATTYPE_MODE);
			this->systemMode->addEnumString(SYSTEM_MODE_COOL);
        	this->systemMode->addEnumString(SYSTEM_MODE_HEAT);
        	this->systemMode->addEnumString(SYSTEM_MODE_FAN);
			this->systemMode->setOnChange(std::bind(&WBecaDevice::systemModeToMcu, this, std::placeholders::_1));
			this->systemMode->setMqttSendChangedValues(true);
        	this->addProperty(systemMode);
            this->fanMode = new WProperty(PROP_FANMODE, TITL_FANMODE, STRING, 6);
        	this->fanMode->setAtType(ATTYPE_FANMODE);
        	this->fanMode->addEnumString(FAN_MODE_LOW);
        	this->fanMode->addEnumString(FAN_MODE_MEDIUM);
			this->fanMode->addEnumString(FAN_MODE_HIGH);
			this->fanMode->addEnumString(FAN_MODE_AUTO);
			this->fanMode->setOnChange(std::bind(&WBecaDevice::fanModeToMcu, this, std::placeholders::_1));
			this->fanMode->setMqttSendChangedValues(true);
        	this->addProperty(fanMode);
    	}
		/* 
		* New OverAllMode for easier integration
		* https://iot.mozilla.org/schemas/#ThermostatModeProperty
		* https://www.home-assistant.io/integrations/climate.mqtt/
		*/

        this->mode = new WProperty(PROP_MODE, TITL_MODE, STRING, 8);
		this->mode->setVisibility(ALL);
    	this->mode->setAtType(ATTYPE_MODE); 
    	this->mode->addEnumString(MODE_OFF);
		if (getThermostatModel() == MODEL_BHT_002_GBLW) {
			this->mode->addEnumString(MODE_AUTO);
		}
		this->mode->addEnumString(MODE_HEAT);
		if (getThermostatModel() == MODEL_BAC_002_ALW) {
			this->mode->addEnumString(MODE_COOL);
    		this->mode->addEnumString(MODE_FAN);
		}
    	this->mode->setOnChange(std::bind(&WBecaDevice::modeToMcu, this, std::placeholders::_1));
		this->mode->setOnValueRequest([this](WProperty* p) {updateModeAndAction();});
		this->mode->setMqttSendChangedValues(true);
    	this->addProperty(mode);

		this->preset = new WProperty(PROP_PRESET, TITL_PRESET, STRING, 9);
		this->preset->setVisibility(ALL);
		this->preset->setAtType(ATTYPE_PRESET); 
		this->preset->addEnumString(PRESET_NONE);
		this->preset->addEnumString(PRESET_AWAY);
		if (getThermostatModel() == MODEL_BAC_002_ALW) {
			this->preset->addEnumString(PRESET_SCHEDULER);
		}
		this->preset->setOnChange(std::bind(&WBecaDevice::presetToMcu, this, std::placeholders::_1));
		this->preset->setOnValueRequest([this](WProperty* p) {updatePreset();});
		this->preset->setMqttSendChangedValues(true);
		this->addProperty(preset);

		this->action = new WProperty(PROP_ACTION, TITL_ACTION, STRING, 7);
		this->action->setAtType(ATTYPE_ACTION); 
		this->action->addEnumString(ACTION_OFF);
		this->action->addEnumString(ACTION_HEATING);
		this->action->addEnumString(ACTION_IDLE);
		if (getThermostatModel() == MODEL_BHT_002_GBLW) {
		} else if (getThermostatModel() == MODEL_BAC_002_ALW) {
			this->action->addEnumString(ACTION_COOLING);
			this->action->addEnumString(ACTION_FAN);
		}
		this->action->setMqttSendChangedValues(true);
		this->action->setReadOnly(true);
		this->addProperty(action);


        // The active input stays fixed until reboot. Legacy settings with both
        // bits set prefer heating, and BHT has no cooling input.
        const byte relayFlags = becaBits1->getByte();
        supportingHeatingRelay = relayFlags & BECABITS1_RELAY_HEAT;
        supportingCoolingRelay = !supportingHeatingRelay && getThermostatModel() == MODEL_BAC_002_ALW &&
                                 (relayFlags & BECABITS1_RELAY_COOL);
		if (isSupportingHeatingRelay()) pinMode(PIN_STATE_HEATING_RELAY, INPUT);
    	else if (isSupportingCoolingRelay()) pinMode(PIN_STATE_COOLING_RELAY, INPUT);
		this->state = nullptr;
		this->state = new WProperty(PROP_STATE, TITL_STATE, STRING, 7);
		this->state->setAtType(ATTYPE_HEATINGCOOLING);
		this->state->setReadOnly(true);
		this->state->addEnumString(STATE_OFF);
		this->state->addEnumString(STATE_HEATING);
		if (getThermostatModel() == MODEL_BAC_002_ALW){
			this->state->addEnumString(STATE_COOLING);
			this->state->addEnumString(STATE_FAN);
		}
		this->state->setMqttSendChangedValues(true);
		this->state->setOnValueRequest([this](WProperty* p) {updateModeAndAction();});
		this->addProperty(state);

    	//schedulesDayOffset
    	this->schedulesDayOffset = network->getSettings()->setByte(PROP_SCHEDULESDAYOFFSET,
			(network->getSettingsOld() && network->getSettingsOld()->existsSetting(PROP_SCHEDULESDAYOFFSET) ? network->getSettingsOld()->getByte(PROP_SCHEDULESDAYOFFSET) : 0));


		this->mcuId = new WProperty(PROP_MCUID, nullptr, STRING);
		this->mcuId->setVisibility(ALL);
		this->mcuId->setReadOnly(true);
		this->addProperty(mcuId);

		// Pages
		WPage * schedulePage=new WPage(ID_PAGE_SCHEDULE, TITLE_PAGE_SCHEDULE);
		schedulePage->setPrintPage([this,schedulePage](AsyncWebServerRequest* request, WCheckedPrint* page) {
			if (!receivedSchedules()) { page->print(F("Schedules are not available yet; waiting for the controller.")); return; }
			page->format(HTTP_CONFIG_PAGE_BEGIN, ((String)getId()+"_"+schedulePage->getId()).c_str(), this->network->getCsrfToken());
			const bool timed = this->wClock->isValidTime();
            char baseline[2 * (sizeof schedules + 3) + 1];
            scheduleBaseline(baseline);
            char step[6], maximum[6];
            const double factor = getTemperatureFactor();
            dtostrf(1.0 / factor, 0, 1, step);
            dtostrf(factor > 255.0 / 35.0 ? 255.0 / factor : 35.0, 0, 1, maximum);
            const unsigned minimum = getThermostatModel() == MODEL_BAC_002_ALW ? 10U : 5U;
            page->format(HTTP_CONFIG_SCHTAB_HEAD, baseline,
                timed ? (this->wClock->getWeekDay() + getSchedulesDayOffset()) % 7 : -1,
                timed ? this->wClock->getHours() * 60 + this->wClock->getMinutes() : -1,
                static_cast<unsigned>(getSchedulesDayOffset()), minimum, maximum);
            bool panelLimits = false;
            const char weekdays[] = "SunMonTueWedThuFriSat";
            auto weekday = [&](unsigned day) { return weekdays + 3 * ((day + 7 - getSchedulesDayOffset() % 7) % 7); };
            for (const char* day = SCHEDULES_DAYS; *day; ++day) {
                if (day == SCHEDULES_DAYS) page->format(PSTR("<fieldset><legend>%.3s–%.3s</legend>"), weekday(1), weekday(5));
                else page->format(PSTR("<fieldset><legend>%.3s</legend>"), weekday(day == SCHEDULES_DAYS + 1 ? 6 : 0));
                for (const char* period = SCHEDULES_PERIODS; *period; ++period) {
                    page->format(PSTR("<fieldset class='schedule-period'><legend>Period %c</legend>"), *period);
                    const char keyH[] = {*day, *period, 'h', 0}, keyT[] = {*day, *period, 't', 0};
                    const String target = getSchedulesValue(keyT);
                    const byte raw = schedules[getSchedulesStartAddress(keyT) + 2];
                    // The panel may have wider installer limits. Its original
                    // value must not block saving a different period without JS.
                    const bool low = raw < minimum * factor, high = raw > 35 * factor;
                    panelLimits |= low || high;
                    page->format(HTTP_CONFIG_SCHTAB_TD, *day, *period, getSchedulesValue(keyH).c_str(),
                                 *day, *period, low ? target.c_str() : (minimum == 10 ? "10" : "5"),
                                 high ? target.c_str() : maximum, step, target.c_str());
					page->print(F("</fieldset>"));
				}
				page->print(F("</fieldset>"));
			}
			page->format(HTTP_CONFIG_SCHTAB_FOOT, VERSION);
            if (panelLimits)
                page->format(PSTR("<p>Some panel targets are outside the remote range. Keep them or choose %u–%s &deg;C.</p>"), minimum, maximum);
			page->format(HTTP_CONFIG_SAVE_BUTTON);
			page->format(HTTP_HOME_BUTTON);

		});
		schedulePage->setSubmittedPage([this,schedulePage](AsyncWebServerRequest* request, WCheckedPrint* page) {
            if (!receivedSchedules() || !controllerReady()) {
                this->network->setPageStatus(page, 503);
                page->print(F("Schedules are not available yet; no changes saved."));
                return;
            }
            char baseline[2 * (sizeof schedules + 3) + 1];
            scheduleBaseline(baseline);
            if (getValueOrEmpty(request, "baseline") != baseline) {
                this->network->setPageStatus(page, 409);
                printScheduleConflict(request, page);
                return;
            }
            byte previous[sizeof(schedules)];
            memcpy(previous, schedules, sizeof(schedules));
            bool valid = true;
            schedulesChanged = false;
            for (const char* day = SCHEDULES_DAYS; *day && valid; ++day) {
                for (const char* period = SCHEDULES_PERIODS; *period && valid; ++period) {
                    char key[] = {*day, *period, 'h', 0};
                    valid = processSchedulesKeyValue(key, getValueOrEmpty(request, key).c_str());
                    key[2] = 't';
                    valid = valid && processSchedulesKeyValue(key, getValueOrEmpty(request, key).c_str());
                }
            }
            if (!valid || !validSchedulesOrder()) {
                memcpy(schedules, previous, sizeof(schedules));
                schedulesChanged = false;
                this->network->setPageStatus(page, 400);
                page->print(F("Invalid schedules; no changes saved"));
                return;
            }
			if (schedulesChanged) {
				this->schedulesToMcu();
				page->print(F("Schedule sent to the thermostat."));
			} else {
				page->print(F("Nothing has been changed"));
			}
		});
		this->addPage(schedulePage);

		// Pages reinit		
		WPage * reinitPage=new WPage(ID_PAGE_REINIT, TITLE_PAGE_REINIT);
		reinitPage->setPrintPage([this,reinitPage](AsyncWebServerRequest *request, WCheckedPrint* page) {
			page->print(F("<p>This restarts communication with the thermostat controller and requests its current state. It does not restart the ESP8266 or erase Wi-Fi, MQTT or thermostat settings and schedules.</p>"));
			page->format(PSTR("<form action='/save_thermostat_reinit' method='post'><input type='hidden' name='csrf' value='%s'><button type='submit' name='confirm' value='1'>Confirm resync</button></form>"), this->network->getCsrfToken());
			page->print(F("<form action='/config' method='get'><button type='submit'>Cancel</button></form>"));
		});
		reinitPage->setSubmittedPage([this,reinitPage](AsyncWebServerRequest *request, WCheckedPrint* page) {
            if (request->method() != HTTP_POST || !request->hasParam("confirm", true) ||
                request->getParam("confirm", true)->value() != "1") {
                page->print(F("Resynchronization was not confirmed. No action was taken."));
                return;
            }
            startMcuInitialize();
            page->print(F("Resynchronization requested. The controller state will refresh when it replies."));
		});
		this->addPage(reinitPage);
		

        lastHeartBeat = lastScheduleNotify = lastLongLoop = lastTimeRequested = lastTimeSent = 0;
		timeIsRequested = timeIsRequestedLocaltime = timeIsRequestedSendZeroSecs = false;
		resetAll();

	}

    virtual void printConfigPage(AsyncWebServerRequest *request, WCheckedPrint* page) override {
        page->format(HTTP_CONFIG_PAGE_BEGIN, getId(), this->network->getCsrfToken());

    	//ComboBox with model selection
        page->format(HTTP_COMBOBOX_BEGIN, PSTR("Thermostat model:"), "tm");
        if (getThermostatModel() >= COUNT_DEVICE_MODELS)
            page->format(HTTP_COMBOBOX_ITEM, "", HTTP_SELECTED, PSTR("Select the correct model"));
        page->format(HTTP_COMBOBOX_ITEM, "0", (getThermostatModel() == 0 ? HTTP_SELECTED : ""), PSTR("Floor heating (BHT-002-GxLW)"));
        page->format(HTTP_COMBOBOX_ITEM, "1", (getThermostatModel() == 1 ? HTTP_SELECTED : ""), PSTR("Heating, Cooling, Ventilation (BAC-002-ALW)"));
        page->format(HTTP_COMBOBOX_END);

		// Temp precision
		page->format(HTTP_COMBOBOX_BEGIN, PSTR("Temperature Precision (must match your hardware):"), "tp");
		page->format(HTTP_COMBOBOX_ITEM, "05", (getTemperatureFactor() ==  2.0f ? HTTP_SELECTED : ""), PSTR("0.5 (default for most Devices)"));
		page->format(HTTP_COMBOBOX_ITEM, "10", (getTemperatureFactor() ==  1.0f ? HTTP_SELECTED : ""), PSTR("1.0 (untested)"));
		page->format(HTTP_COMBOBOX_ITEM, "01", (getTemperatureFactor() == 10.0f ? HTTP_SELECTED : ""), PSTR("0.1 (only if supported by hardware)"));
		page->format(HTTP_COMBOBOX_END);

		//Checkbox with support for relay
		int rsMode=(this->isSupportingHeatingRelay() ? 1 :  (this->isSupportingCoolingRelay() ? 2 : 0));
		page->format(HTTP_COMBOBOX_BEGIN, PSTR("Relay connected to GPIO Inputs:"), "rs");
		page->format(HTTP_COMBOBOX_ITEM, "_", (rsMode == 0 ? HTTP_SELECTED : ""), PSTR("No Hardware Hack"));
		page->format(HTTP_COMBOBOX_ITEM, "h", (rsMode == 1 ? HTTP_SELECTED : ""), PSTR("Heating-Relay at GPIO 5"));
        page->format(HTTP_COMBOBOX_ITEM, "c", (rsMode == 2 ? HTTP_SELECTED : ""), PSTR("Cooling relay on GPIO 4 (BAC only)"));
		page->format(HTTP_COMBOBOX_END);

		// Calculated Heating 
		page->format(HTTP_TEXT_FIELD_INTEGER, PSTR("Relay State Calculation: Deadzone/Deadband-Temperature (set here the same value as configured at Thermostat-Setup)"), "dz", 1, deadzoneTemp->getByte());

		// FloorSensor 
		page->format(HTTP_CHECKBOX_OPTION, PSTR("Floor Sensor enabled"),
        "fs", "fs", (floorConfigured ? HTTP_CHECKED : ""), "", PSTR("Enabled"));

		//ComboBox with weekday
    	byte dayOffset = getSchedulesDayOffset();
		page->format(HTTP_COMBOBOX_BEGIN, "Workday schedules:", "ws");
        page->format(HTTP_COMBOBOX_ITEM, "0", (dayOffset == 0 ? HTTP_SELECTED : ""), PSTR("Workday (1-5): Mon-Fri; Weekend (6 - 7): Sat-Sun"));
        page->format(HTTP_COMBOBOX_ITEM, "1", (dayOffset == 1 ? HTTP_SELECTED : ""), PSTR("Workday (1-5): Sun-Thu; Weekend (6 - 7): Fri-Sat"));
        page->format(HTTP_COMBOBOX_ITEM, "2", (dayOffset == 2 ? HTTP_SELECTED : ""), PSTR("Workday (1-5): Sat-Wed; Weekend (6 - 7): Thu-Fri"));
        page->format(HTTP_COMBOBOX_ITEM, "3", (dayOffset == 3 ? HTTP_SELECTED : ""), PSTR("Workday (1-5): Fri-Tue; Weekend (6 - 7): Wed-Thu"));
        page->format(HTTP_COMBOBOX_ITEM, "4", (dayOffset == 4 ? HTTP_SELECTED : ""), PSTR("Workday (1-5): Thu-Mon; Weekend (6 - 7): Tue-Wed"));
        page->format(HTTP_COMBOBOX_ITEM, "5", (dayOffset == 5 ? HTTP_SELECTED : ""), PSTR("Workday (1-5): Wed-Sun; Weekend (6 - 7): Mon-Tue"));
        page->format(HTTP_COMBOBOX_ITEM, "6", (dayOffset == 6 ? HTTP_SELECTED : ""), PSTR("Workday (1-5): Tue-Sat; Weekend (6 - 7): Sun-Mon"));
        page->format(HTTP_COMBOBOX_END);

		page->format(HTTP_THERM_INFO);
		page->format(HTTP_CONFIG_SAVEANDREBOOT_BUTTON);

		page->format(HTTP_HOME_BUTTON);
		return;
    }

    void saveConfigPage(AsyncWebServerRequest *request) override {
        const String model = getValueOrEmpty(request, "tm"), offset = getValueOrEmpty(request, "ws");
        if ((model != "0" && model != "1") || offset.length() != 1 || offset[0] < '0' || offset[0] > '6') {
            network->log()->warning(F("Invalid thermostat configuration ignored"));
            request->send(400, "text/plain", "Invalid thermostat model or day offset");
            return;
        }
        const String precision = getValueOrEmpty(request, "tp"), relay = getValueOrEmpty(request, "rs");
        const String deadzone = getValueOrEmpty(request, "dz"), floor = getValueOrEmpty(request, "fs");
        if ((precision != "05" && precision != "10" && precision != "01") ||
            (relay != "_" && relay != "h" && !(relay == "c" && model == "1")) ||
            (floor.length() && floor != HTTP_TRUE) ||
            deadzone.length() != 1 || deadzone[0] < '1' || deadzone[0] > '5') {
            request->send(400, "text/plain", "Invalid profile or relay. Cooling requires BAC.");
            return;
        }
        // Replace only the form's bits. Preserve the resume preference and
        // reserved storage, including the second byte from older firmware.
        constexpr unsigned fields = static_cast<unsigned>(BECABITS1_RELAY_HEAT) | BECABITS1_RELAY_COOL |
                                    BECABITS1_TEMP_01 | BECABITS1_TEMP_10 | BECABITS1_FLOORSENSOR;
        byte flags = static_cast<byte>(becaBits1->getByte() & ~fields);
        if (relay == "h") flags |= BECABITS1_RELAY_HEAT;
        if (relay == "c") flags |= BECABITS1_RELAY_COOL;
        if (precision == "10") flags |= BECABITS1_TEMP_10;
        if (precision == "01") flags |= BECABITS1_TEMP_01;
        if (floor == HTTP_TRUE) flags |= BECABITS1_FLOORSENSOR;

        thermostatModel->setByte(static_cast<byte>(model[0] - '0'));
        schedulesDayOffset->setByte(static_cast<byte>(offset[0] - '0'));
        becaBits1->setByte(flags);
        deadzoneTemp->setByte(static_cast<byte>(deadzone[0] - '0'));
    }

    void loop(unsigned long now) override {
        // A GPIO edge is authoritative even when nobody reads mode (e.g. MQTT down).
        if (state && (isSupportingHeatingRelay() || isSupportingCoolingRelay())) {
            const bool heat = isSupportingHeatingRelay();
            const bool active = digitalRead(heat ? PIN_STATE_HEATING_RELAY : PIN_STATE_COOLING_RELAY);
            const char* next = active ? (heat ? STATE_HEATING : STATE_COOLING) : STATE_OFF;
            if (!state->equalsString(next)) {
                state->setString(next);
                updateModeAndAction();
            }
        }
        serviceSerial(now);
        if (writes.pending()) {
            serviceWrites();
            // A trace of the readback can yield to MQTT and drain its UART
            // reply. Do not compare that newer timestamp with the old tick.
            now = wMillis();
        }
        if (mcuInitialized && now - lastMcuReceived > 60000UL) startMcuInitialize();

		// to tasks only every second
        if (now - lastLongLoop >= 1000){
            updateCurrentSchedulePeriod(mcuInitialized ? now - lastLongLoop : 0);
            // The six status reports can arrive even when the separate schedule frame was lost.
            if (mcuInitialized && !receivedSchedules() && now - lastMcuAttempt >= 60000UL) {
                lastMcuAttempt = now;
                queryAllDPs();
            }
            if (!lastScheduleNotify && now >= MINIMUM_INTERVAL && network->isMqttConnected() &&
                receivedSchedules() && sendSchedulesToMqtt()) lastScheduleNotify = now;
            if (network->isMqttConnected()) {
                publishMcuAvailability(false);
            } else {
                lastMcuAvailability = -1;
                lastScheduleNotify = 0;
            }
			lastLongLoop=now;
		}

    	if ((HEARTBEAT_INTERVAL > 0)
    			&& ((lastHeartBeat == 0)
    					|| (now - lastHeartBeat > HEARTBEAT_INTERVAL))) {
    		unsigned char heartBeatCommand[] =
    				{ 0x55, 0xAA, 0x00, 0x00, 0x00, 0x00 };
    		commandCharsToSerial(6, heartBeatCommand);
    		lastHeartBeat = now;
    	}
		if (!isMcuInitialized()) mcuInitialize();
		
		if (timeIsRequested && isMcuInitialized() &&  wClock->isValidTime()){
			if (lastTimeSent>0){
				// update time only if seconds == 30
				if (wClock->getSeconds()==30){
					timeIsRequestedSendZeroSecs=false;
					sendActualTimeToBeca(timeIsRequestedLocaltime);
					timeIsRequested=false;
				} else if (timeIsRequestedSendZeroSecs && wClock->getSeconds()%10==0 && now - lastTimeSent > 2000){
					sendActualTimeToBeca(timeIsRequestedLocaltime);
				}
			}  else {
				// send time immediately if it was never set, but do again at next full minute
				timeIsRequestedSendZeroSecs=true;
				sendActualTimeToBeca(timeIsRequestedLocaltime);
			}
		}
    }

#ifdef BECA_PANEL_CAPTURE
    // Single producer per direction, polled by the existing info page.
    template <size_t N>
    struct CaptureWindow {
        static_assert(N && (N & (N - 1)) == 0, "power-of-two capture size");
        uint8_t data[N];
        uint64_t count = 0;
        void append(uint8_t value) { data[count++ & (N - 1)] = value; }

        void render(WCheckedPrint* page) const {
            const char digits[] = "0123456789abcdef";
            char chunk[64];
            const uint64_t end = count;
            uint64_t offset = end > N ? end - N : 0;
            while (offset < end) {
                size_t used = 0;
                while (offset < end && used < sizeof(chunk)) {
                    const uint8_t value = data[offset++ & (N - 1)];
                    chunk[used++] = digits[value >> 4];
                    chunk[used++] = digits[value & 15];
                }
                page->write(reinterpret_cast<const uint8_t*>(chunk), used);
            }
        }
    };
    CaptureWindow<1024> captureRx;
    CaptureWindow<512> captureTx;
    uint64_t captureOverruns = 0;
    uint64_t captureErrors = 0;
    const uint32_t captureBootId = ESP.random();
#endif

    void serviceSerial(unsigned long now) {
        if (receivingDataFromMcu) return; // A slow MQTT log can yield back into this method.
#ifdef BECA_PANEL_CAPTURE
        // The UART core clears these sticky flags on read. Count detection episodes.
        if (Serial.hasOverrun()) ++captureOverruns;
        if (Serial.hasRxError()) ++captureErrors;
#endif
        constexpr int capacity = static_cast<int>(sizeof(receivedCommand));
        if (receiveIndex < -1 || receiveIndex >= capacity - 1) resetAll();

        // Run only on a complete frame, an invalid header or a timeout. A
        // damaged length can span several good frames. Search inside it only
        // once the envelope is known to be invalid, never inside valid data.
        auto consumeBuffered = [&](bool expired) {
            const int size = receiveIndex + 1;
            int keep = size;
            for (int pos = 0; pos < size; ++pos) {
                const byte* data = receivedCommand + pos;
                const int left = size - pos;
                if (data[0] != COMMAND_START[0] || (left > 1 && data[1] != COMMAND_START[1])) continue;
                const int length = left >= 6 ? data[4] * 256 + data[5] : -1;
                if (length > capacity - 7) continue;
                if (length < 0 || left < length + 7) {
                    if (!expired && keep == size) keep = pos;
                    if (!pos && !expired) break;
                    continue;
                }
                byte checksum = 0;
                for (int i = 0; i < length + 6; ++i) checksum += data[i];
                if (checksum != data[length + 6]) continue;
                // Do not open local setup based on a header recovered from
                // inside a damaged packet. Wait for a clean panel request.
                if ((!pos && !recoveredHeader) || (data[3] != 4 && data[3] != 5)) {
                    if (pos) memmove(receivedCommand, data, length + 7);
                    receiveIndex = length + 6;
                    commandLength = length;
                    processSerialCommand(expired ? lastSerialByte : now);
                }
                keep = size;
                pos += length + 6;
            }
            if (keep == size) {
                resetAll();
                return;
            }
            if (keep) {
                // Remember the origin even if only the first 0x55 survived.
                if (size >= 6) recoveredHeader = true;
                memmove(receivedCommand, receivedCommand + keep, size - keep);
            }
            receiveIndex = size - keep - 1;
            commandLength = receiveIndex >= 5 ? receivedCommand[4] * 256 + receivedCommand[5] : -1;
        };
        if (receiveIndex >= 0 && now - lastSerialByte > 1000UL) {
            if (now - lastSerialByte > 60000UL) resetAll();
            else consumeBuffered(true);
        }
        while (Serial.available() > 0) {
            const int value = Serial.read();
            if (value < 0) break;
            const auto inChar = static_cast<unsigned char>(value);
#ifdef BECA_PANEL_CAPTURE
            captureRx.append(inChar);
#endif
            lastSerialByte = now;
            const unsigned pos = static_cast<unsigned>(receiveIndex) + 1U;
            receiveIndex = static_cast<int>(pos);
            receivedCommand[pos] = inChar;
            if ((pos < sizeof(COMMAND_START) && COMMAND_START[pos] != inChar) ||
                receiveIndex == 5 || receiveIndex - 6 == commandLength || receiveIndex == capacity - 1)
                consumeBuffered(false);
        }
    }
    unsigned char* getCommand() {
    	return receivedCommand;
    }

    int getCommandLength() {
    	return commandLength;
    }

    String getCommandAsString(size_t length, unsigned char* command) {
        String result;
        if (!command || length == 0 || length > sizeof(receivedCommand)) return result;
        result.reserve(length * 3);
        const char digits[] = "0123456789abcdef";
        for (size_t i = 0; i < length; ++i) {
            if (i) result += ' ';
            result += digits[static_cast<unsigned>(command[i]) >> 4U];
            result += digits[command[i] & 15U];
        }
        return result;
    }

	 String getIncomingCommandAsString() {
    	return getCommandAsString(commandLength + 6, receivedCommand);
    }

    void commandHexStrToSerial(String command) {
        command.trim();
        command.replace(" ", "");
        command.toLowerCase();
        const unsigned length = command.length() / 2;
        if (length < 6 || length > 128 || command.length() % 2) return;
        unsigned char cmd[128];
        for (unsigned i = 0; i < length; ++i) {
            const int high = getIndex(command.charAt(i * 2));
            const int low = getIndex(command.charAt(i * 2 + 1));
            if (high < 0 || low < 0) return;
            cmd[i] = high * 16 + low;
        }
        if (cmd[0] != 0x55 || cmd[1] != 0xaa || cmd[4] * 256U + cmd[5] != length - 6) return;
        commandCharsToSerial(length, cmd);
    }

    void commandCharsToSerial(unsigned int length, unsigned char* command) {
        if (!command || length < 6 || length > sizeof(receivedCommand) - 1) return;
        byte checksum = 0;
        for (unsigned i = 0; i < length; ++i) checksum += command[i];
        if (writes.failed) return;
        const size_t sent = Serial.write(command, length);
        const bool complete = sent == length && Serial.write(checksum) == 1;
#ifdef BECA_PANEL_CAPTURE
        for (size_t i = 0; i < sent; ++i) captureTx.append(command[i]);
        if (complete) captureTx.append(checksum);
#endif
        if (!complete) {
            // Stop the remaining writes in this batch. The handshake has its
            // own bounded retry timer for incomplete non-actuator frames.
            if (command[3] == 0x06) writes.failed = true;
            network->log()->warning(F("Incomplete UART write"));
            return;
        }
        if (command[3] == 0x06 && length >= 11) writes.sent({command[6], command[7]}, wMillis());
        if (network->log()->isEnabled(LOG_LEVEL_TRACE))
            network->log()->trace(F("commandCharsToSerial: %s, ChckSum 0x%02x"),
                getCommandAsString(length, command).c_str(), checksum);
    }

    void serviceWrites() {
        const auto recovery = writes.service(wMillis());
        if (recovery == WMcuWrites::Recovery::Read) queryAllDPs();
        else if (recovery == WMcuWrites::Recovery::Resync) startMcuInitialize();
    }

    bool publishMcuAvailability(bool force) {
        const bool online = acceptsCommands();
        if (!force && lastMcuAvailability == static_cast<int>(online)) return true;
        String topic(network->getMqttTopic());
        if (!topic.length() || !topic.concat(F("/tele/mcu")) ||
            !network->publishMqtt(topic.c_str(), online ? "Online" : "Offline", true)) {
            lastMcuAvailability = -1;
            return false;
        }
        lastMcuAvailability = online;
        return true;
    }

    void refreshMqttState() {
        // Replace the previous boot's retained MCU status before the ESP announces its online LWT.
        if (!publishMcuAvailability(true)) network->disconnectMqtt();
        lastScheduleNotify = 0;
        queryAllDPs();
    }

    void queryAllDPs() {
    	//55 AA 00 08 00 00
    	unsigned char queryStateCommand[] = { 0x55, 0xAA, 0x00, 0x08, 0x00, 0x00 };
    	commandCharsToSerial(6, queryStateCommand);
    }

    void cancelConfiguration() {
    	reportNetworkToMcu(mcuNetworkMode::MCU_NETWORKMODE_NOTCONNECTED);
    }
	void reportNetworkToMcu(mcuNetworkMode state) {
		unsigned char mcuCommand[] = { 0x55, 0xaa, 0x00, 0x03, 0x00, 0x01,
				static_cast<unsigned char>(state) };
		commandCharsToSerial(7, mcuCommand);
	}

	void sendActualTimeToBecaRequested(bool localtime) {
		timeIsRequested=true;
		timeIsRequestedLocaltime=localtime;
	}

    void sendActualTimeToBeca(bool localtime) {
        if (!wClock->isValidTime()) {
            sendActualTimeToBecaRequested(localtime);
            return;
        }
        const unsigned long epoch = localtime ? wClock->getEpochTimeLocal() : wClock->getEpochTime();
        const byte dayOffset = localtime ? getSchedulesDayOffset() : 0;
        TIME_T time;
        wClock->BreakTime(epoch + dayOffset * SECS_PER_DAY, time);
        const byte year = time.year % 100;
        const byte weekday = time.day_of_week == 1 ? 7 : time.day_of_week - 1;
        byte divider = 1;
        if (localtime) divider = SECONDS_DIVIDER;
        // Some MCUs round early seconds up to 30. Send zero until the scheduled sync at :30.
        const byte seconds = localtime && timeIsRequestedSendZeroSecs ? 0 : time.second / divider;

        network->log()->trace(F("sendActual%sTimeToBeca %lu + %d days: %02d.%02d.%02d %02d:%02d:%02d (/%d=%d) (dow: %d)"),
            localtime ? "Local" : "GMT", epoch, dayOffset, year, time.month, time.day_of_month,
            time.hour, time.minute, time.second, divider, seconds, weekday);
        // Tuya 0x0c returns UTC through seconds. Only 0x1c carries a weekday.
        const byte length = localtime ? 8 : 7;
        unsigned char command[] = {0x55, 0xaa, 0x00, static_cast<byte>(localtime ? 0x1c : 0x0c),
            0x00, length, 0x01, year, time.month, time.day_of_month, time.hour, time.minute, seconds, weekday};
        commandCharsToSerial(6 + length, command);
        lastTimeSent = wMillis();
    }

    void printHomeControls(WCheckedPrint* page) override {
        page->print(F("<section class='dashboard'><div class='fresh'><span role='status'></span><a href='/config'>Refresh</a></div>"));
        if (writes.pending()) {
            page->print(F("<p data-pending>Waiting for confirmation. Refresh to check the controller.</p></section>"));
            return;
        }
        if (!controllerReady()) {
            page->print(getThermostatModel() >= COUNT_DEVICE_MODELS
                ? F("<p>Controls paused. <a href='/thermostat'>Select the correct model</a>.</p></section>")
                : F("<p>Waiting for the thermostat controller.</p></section>"));
            return;
        }
        const double temperature = actualTemperature->getDouble();
        const unsigned minimum = getThermostatModel() == MODEL_BAC_002_ALW ? 10U : 5U;
        const unsigned arc = temperature > minimum ? (temperature < 35 ?
            static_cast<unsigned>((temperature - minimum) * 270 / (35 - minimum)) : 270U) : 0U;
        const char* activity = action->isNull() ? "unknown" : action->c_str();
        page->format(PSTR("<form method='post' action='/save_control' autocomplete='off'><input type='hidden' name='csrf' value='%s'>"),
                     network->getCsrfToken());
        page->format(PSTR("<section class='climate' aria-label='Temperature'><div class='dial' style='--arc:%udeg'><div class='reading'><span>Current temperature</span><strong>"), arc);
        if (actualTemperature->isNull()) page->print(F("&mdash;"));
        else page->print(temperature, 1);
        // The controller can report a floor reading as its control temperature.
        const bool estimated = !isSupportingHeatingRelay() && !isSupportingCoolingRelay();
        page->format(PSTR("<small>&deg;C</small></strong><span class='activity' data-state='%s'>%s%s</span>"),
            activity, estimated && !action->isNull() ? "Est. " : "", activity);
        if (actualTemperature->isNull()) page->print(F("<span>Check sensor</span>"));
        const bool editable = !targetTemperature->isReadOnly() && !targetTemperature->isNull();
        const auto next = nextResumePeriod();
        char when[24] = {}, fragment[5] = {};
        if (next.period >= 0) {
            char prefix[13] = {};
            if (next.days == 1) strcpy(prefix, "tomorrow ");
            if (next.days > 1) snprintf(prefix, sizeof prefix, "in %u days ", static_cast<unsigned>(next.days));
            snprintf(when, sizeof when, "%s%02u:%02u", prefix, next.minute / 60, next.minute % 60);
            snprintf(fragment, sizeof fragment, "#%c%ch", SCHEDULES_DAYS[next.period / 18], SCHEDULES_PERIODS[(next.period % 18) / 3]);
        }
        if (editable) {
            page->print(F("<span class='confirmed'>Target "));
            page->print(targetTemperature->getDouble(), 1);
            page->print(F(" &deg;C</span>"));
        } else if (targetTemperature->isReadOnly()) {
            page->print(F("<span class='confirmed'>Target managed by ECO</span>"));
        } else {
            page->print(F("<span class='confirmed'>Target unavailable</span>"));
        }
        page->print(F("</div></div>"));
        if (editable) {
            page->format(PSTR("<div class='target'><label for='target'>Setpoint (&deg;C)</label><div class='stepper'><input id='target' name='targetTemperature' type='number' min='%u' max='35' step='"),
                         minimum);
            page->print(getTemperaturePrecision(), 1);
            page->print(F("' value='"));
            page->print(targetTemperature->getDouble(), 1);
            page->print(F("' required></div>"));
            printApply(page, targetTemperature);
            page->print(F("</div>"));
            if (schedulesMode->equalsString(SCHEDULES_MODE_AUTO))
                page->print(F("<small class='manual'>Setting a target starts manual mode.</small>"));
        }
        page->print(F("</section><section class='settings' aria-label='Climate controls'>"));
        const bool heatingOnly = getThermostatModel() == MODEL_BHT_002_GBLW;
        for (auto property : {mode, preset, fanMode}) {
            if (!property || (property == preset && !deviceOn->getBoolean())) continue;
            const char* current = property->c_str();
            page->format(PSTR("<div class='choice'><label>%s<select name='%s'>"), heatingOnly ? (property == mode ? "Control" : "Eco") : property->getTitle(), property->getId());
            for (auto item = property->enumValues(); item; item = item->next) {
                const char* choice = item->c_str();
                const char* label = choice;
                if (heatingOnly && property == mode) {
                    if (!strcmp(choice, MODE_HEAT)) label = "Manual";
                    else if (!strcmp(choice, MODE_AUTO)) label = "Schedule";
                } else if (!heatingOnly && property == mode && !strcmp(choice, MODE_FAN)) {
                    label = "Fan";
                } else if (heatingOnly && property == preset) {
                    label = !strcmp(choice, PRESET_AWAY) ? "On" : "Off";
                }
                page->format(PSTR("<option value='%s' %s>%s</option>"), choice, current && strcmp(choice, current) == 0 ? HTTP_SELECTED : "", label);
            }
            page->print(F("</select></label>"));
            printApply(page, property);
            page->print(F("</div>"));
            if (property == (heatingOnly ? mode : preset)) {
                printHomeToggle(page, switchBackToAuto, PSTR("Resume schedule at next period"));
            }
        }
        printHomeToggle(page, locked, PSTR("Keypad lock"));
        page->format(PSTR("</section></form><a class='program' href='/thermostat_schedules%s' data-when='%s'%s>"),
                     fragment, when, deviceOn->getBoolean() ? "" : " data-off");
        printResumeHint(page, next.period, when);
        page->print(F("<span>Weekly schedule &rarr;</span></a></section>"));
    }

    static void printHomeToggle(WCheckedPrint* page, WProperty* property, const char* label) {
        const char* id = property->getId();
        const bool enabled = property->getBoolean();
        page->format(PSTR("<input type='hidden' name='%s' value='%s'>"
                          "<button class='keypad' type='submit' name='apply' value='%s' formnovalidate"
                          " role='switch' aria-checked='%s'>%s <span aria-hidden='true'>%s</span></button>"),
                     id, enabled ? "false" : "true", id, enabled ? "true" : "false", label, enabled ? "On" : "Off");
    }

    void printResumeHint(WCheckedPrint* page, int period, const char* when) {
        if (period < 0) page->print(F("<small>Next period unavailable</small>"));
        else {
            const bool manual = schedulesMode->equalsString(SCHEDULES_MODE_OFF);
            const bool hold = manual && deviceOn->getBoolean() && !ecoMode->getBoolean();
            page->format(PSTR("<b><small>%s</small>%s &middot; "), hold ?
                         (switchBackToAuto->getBoolean() ? "Resumes" : "Next period · hold active") : "Next period", when);
            page->print(schedules[period + 2] / getTemperatureFactor(), 1);
            page->print(F(" &deg;C</b>"));
        }
    }

    static void printApply(WCheckedPrint* page, WProperty* property) {
        page->format(PSTR("<button type='submit' name='apply' value='%s'"), property->getId());
        if (property->getType() != DOUBLE) page->print(F(" formnovalidate"));
        page->print(property->getType() == DOUBLE ? F(">Set target</button>") : F(">Apply</button>"));
    }

    bool submitHomeControl(AsyncWebServerRequest* request) override {
        // The /save_ dispatcher has already checked POST, authentication and CSRF.
        if (!controllerReady() || writes.pending()) { request->send(503); return true; }
        // The script reads back a fresh snapshot after acceptance. Plain
        // forms use Post/Redirect/Get and never repeat a write on reload.
        auto accepted = [request]() {
            if (request->hasParam("controls", false)) request->send(202);
            else request->redirect(URI_CONFIG, 303);
        };
        auto command = request->getParam("apply", true);
        if (command) {
            if (command->value() == PROP_SWITCHBACKTOAUTO) {
                auto field = request->getParam(PROP_SWITCHBACKTOAUTO, true);
                if (!field || !((field->value().length() == 4 && field->value() == "true") ||
                                (field->value().length() == 5 && field->value() == "false"))) {
                    request->send(400); return true;
                }
                const bool enabled = field->value() == "true";
                const int error = saveSettings(enabled);
                if (error) { request->send(error); return true; }
                accepted();
                return true;
            }
            for (WProperty* property : {targetTemperature, mode, preset, fanMode, locked}) {
                if (!property || command->value() != property->getId()) continue;
                auto field = request->getParam(property->getId(), true);
                if (field && field->value().length() <= 16 &&
                    strlen(field->value().c_str()) == field->value().length() && property->parse(field->value())) {
                    accepted();
                    return true;
                }
            }
        }
        request->send_P(400, CT_TEXT_PLAIN, PSTR("Invalid control; reload the page"));
        return true;
    }

    void bindWebServerCalls(AsyncWebServer* webServer) override {
    	String deviceBase("/things/");
    	deviceBase.concat(getId());
    	deviceBase.concat("/");
    	deviceBase.concat(SCHEDULES);
    	webServer->on(deviceBase.c_str(), HTTP_GET, [this](AsyncWebServerRequest *request){
			 sendSchedules(request);
		});
    }

    // Keep WDevice's virtual callback ABI. The dispatch contract is covered by test_argument_roles.
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    void handleUnknownMqttCallback(const String&, const String& partialTopic, const String& payload, unsigned int length) override {
        if (partialTopic == SCHEDULES || partialTopic == "schedules/") {
            if (!receivedSchedules()) return;
            if (length) {
                WJsonParser parser;
                byte previous[sizeof(schedules)];
                memcpy(previous, schedules, sizeof(schedules));
                schedulesChanged = false;
                const bool valid = parser.parse(payload.c_str(),
                    [this](const char* key, const char* value) { processSchedulesKeyValue(key, value); },
                    [this](const char* key, const char* value) { return validSchedulesKeyValue(key, value); });
                if (!valid || !validSchedulesOrder()) {
                    memcpy(schedules, previous, sizeof(schedules));
                    schedulesChanged = false;
                    network->log()->warning(F("Invalid schedule command ignored"));
                    return;
                }
                if (schedulesChanged) {
                    schedulesToMcu();
                    return; // Publish only after the MCU reports its program.
                }
            }
            sendSchedulesToMqtt();
    	} else if (partialTopic.equals(MCUCOMMAND)) {
			//send to MCU
			commandHexStrToSerial(payload);
		} else if (partialTopic.equals("wifiap")) {
			network->setDesiredModeAp();
		} else if (partialTopic.equals("wififallback")) {
			network->setDesiredModeFallback();
		} else if (partialTopic.equals("wifistation") || partialTopic.equals("wfistation")) {
			network->setDesiredModeStation();
		}
    }

	bool sendSchedulesToMqtt(){
        if (!receivedSchedules()) return false;
		WStringStream* response = network->getMQTTResponseStream();
		WJson json(response);
        writeSchedulesJson(json);
        String topic;
        return network->mqttStatePrefix(topic, getId()) && topic.concat(SCHEDULES)
            && network->publishMqtt(topic.c_str(), response);
	}


    static int getSchedulesPeriod(const char* key) {
        if (!key || strlen(key) != 3 || key[1] < '1' || key[1] > '6') return -1;
        return key[1] - '1';
    }

    // One group per weekday class, six [minute, hour, temperature] records.
    static int getSchedulesStartAddress(const char* key) {
        const int period = getSchedulesPeriod(key);
        if (period < 0) return -1;
        const char* group = strchr(SCHEDULES_DAYS, key[0]);
        return group ? static_cast<int>(group - SCHEDULES_DAYS) * 18 + period * 3 : -1;
    }

    String getSchedulesValue(const char* key) {
        const int start = getSchedulesStartAddress(key);
        if (start < 0) return {};
        char buf[8];
        if (key[2] == 'h') {
            snprintf(buf, sizeof buf, "%02u:%02u", static_cast<unsigned>(schedules[start + 1]),
                     static_cast<unsigned>(schedules[start]));
        } else if (key[2] == 't') {
            dtostrf(schedules[start + 2] / getTemperatureFactor(), 0, 1, buf);
        } else return {};
        return String(buf);
    }
    // Exact contents and interpretation of the program shown by this form.
    void scheduleBaseline(char* out) {
        const byte profile[] = {static_cast<byte>(getThermostatModel()),
            static_cast<byte>(getTemperatureFactor()), getSchedulesDayOffset()};
        auto append = [&out](byte b) {
            static const char digits[] = "0123456789abcdef";
            *out++ = digits[b >> 4U];
            *out++ = digits[b & 15U];
        };
        for (byte b : profile) append(b);
        for (byte b : schedules) append(b);
        *out = 0;
    }

    void printScheduleConflict(AsyncWebServerRequest* request, WCheckedPrint* page) {
        page->print(F("<p>The program changed or this form has expired. Nothing was sent. "
                      "<a href='/thermostat_schedules' target='_blank' rel='noopener'>Open the current program in a new tab</a> "
                      "and use your draft below to review your edits.</p>"
                      "<table id='conflict'><caption>Program comparison (time / &deg;C)</caption>"
                      "<tr><th scope='col'>Group / period</th><th scope='col'>Your draft</th><th scope='col'>Current</th></tr>"));
        const char* groups[] = {"Days 1–5", "Day 6", "Day 7"};
        for (const char* day = SCHEDULES_DAYS; *day; ++day) {
            for (const char* period = SCHEDULES_PERIODS; *period; ++period) {
                char key[] = {*day, *period, 'h', 0};
                page->format(PSTR("<tr><th scope='row'>%s / %c</th><td>"), groups[day - SCHEDULES_DAYS], *period);
                for (char kind : {'h', 't'}) {
                    key[2] = kind;
                    const String value = getValueOrEmpty(request, key);
                    if (kind == 't') page->print(F(" / "));
                    // Only display short numeric form values, including exponent notation.
                    if (value.length() && value.length() <= 16 &&
                        strspn(value.c_str(), "0123456789:.eE+-") == value.length()) page->print(value);
                    else page->print(F("—"));
                }
                key[2] = 'h';
                String time = getSchedulesValue(key);
                key[2] = 't';
                page->format(PSTR("</td><td>%s / %s</td></tr>"), time.c_str(), getSchedulesValue(key).c_str());
            }
        }
        page->format(PSTR("</table><script defer src='/program.js?d4-%s'></script>"), VERSION);
    }

    bool validSchedulesKeyValue(const char* key, const char* value, byte* encoded = nullptr) {
        const int start = getSchedulesStartAddress(key);
        if (!value || start < 0) return false;
        if (key[2] == 'h') {
            const size_t length = strlen(value);
            const size_t colon = length == 4 ? 1 : 2;
            if ((length != 4 && length != 5) || value[colon] != ':') return false;
            for (size_t i = 0; i < length; ++i)
                if (i != colon && (value[i] < '0' || value[i] > '9')) return false;
            const int hour = (colon == 2 ? (value[0] - '0') * 10 : 0) + (value[colon - 1] - '0');
            const int minute = (value[colon + 1] - '0') * 10 + (value[colon + 2] - '0');
            if (hour >= 24 || minute >= 60) return false;
            if (encoded) {
                encoded[0] = static_cast<byte>(minute);
                encoded[1] = static_cast<byte>(hour);
            }
            return true;
        }
        if (key[2] != 't' || !*value) return false;
        char* end;
        const double temperature = strtod(value, &end);
        const double raw = temperature * getTemperatureFactor();
        const double minimum = getThermostatModel() == MODEL_BAC_002_ALW ? 10.0 : 5.0;
        if (end == value || *end || !std::isfinite(temperature) || temperature < 5 ||
            temperature > 45 || raw > 255 || fabs(raw - round(raw)) >= 0.001) return false;
        // A 36-field form includes unedited panel-only values. Never let a
        // copy, a draft or an MQTT update introduce one in another slot.
        if ((temperature < minimum || temperature > 35) && round(raw) != schedules[start + 2]) return false;
        if (encoded) encoded[0] = static_cast<byte>(round(raw));
        return true;
    }
    bool validSchedulesOrder(const byte* program = nullptr) const {
        if (!program) program = schedules;
        for (unsigned day = 0; day < 3; ++day) {
            int previous = -1;
            for (unsigned period = 0; period < 6; ++period) {
                const unsigned index = day * 18 + period * 3;
                if (program[index] > 59 || program[index + 1] > 23) return false;
                const int minute = program[index + 1] * 60 + program[index];
                if (minute < previous && !(period == 5 && minute == 0)) return false;
                previous = minute;
            }
        }
        return true;
    }

    bool processSchedulesKeyValue(const char* key, const char* value) {
        byte encoded[2];
        if (!validSchedulesKeyValue(key, value, encoded)) return false;
        const bool time = key[2] == 'h';
        byte* field = schedules + getSchedulesStartAddress(key) + (time ? 0 : 2);
        const size_t size = time ? 2 : 1;
        if (memcmp(field, encoded, size) != 0) {
            schedulesChanged = true;
            memcpy(field, encoded, size);
        }
        return true;
    }
    void sendSchedules(AsyncWebServerRequest* request) {
        if (!receivedSchedules()) { request->send(503, APPLICATION_JSON, "{\"error\":\"Schedules not available\"}"); return; }
        network->sendJson(request, [this](WJson& json) { writeSchedulesJson(json); });
    }

    void writeSchedulesJson(WJson& json) {
        json.beginObject();
        for (byte day = 0; day < 3; ++day) toJsonSchedules(&json, day);
        json.endObject();
    }

    virtual void toJsonSchedules(WJson* json, byte schedulesDay) {
    	byte startAddr = 0;
		char dayChar = SCHEDULES_DAYS[0];
		switch (schedulesDay) {
		case 1 :
			startAddr = 18;
			dayChar = SCHEDULES_DAYS[1];
			break;
		case 2 :
			startAddr = 36;
			dayChar = SCHEDULES_DAYS[2];
			break;
		default:
            // Day group 0 and unsupported groups retain the workday defaults.
            break;
		}
            char timeStr[8];
        char buffer[4];
    	buffer[0] = dayChar;
    	buffer[3] = '\0';
    	for (int i = 0; i < 6; i++) {
    		buffer[1] = SCHEDULES_PERIODS[i];
		snprintf(timeStr, sizeof(timeStr), "%02d:%02d", schedules[startAddr + i * 3 + 1], schedules[startAddr + i * 3 + 0]);
    		buffer[2] = 'h';
    		json->propertyString(buffer, timeStr);
    		buffer[2] = 't';
    		json->propertyDouble(buffer, (double) schedules[startAddr + i * 3 + 2]	/ getTemperatureFactor());
    	}
    }

	void setOnConfigurationRequest(THandlerFunction onConfigurationRequest) {
		this->onConfigurationRequest = std::move(onConfigurationRequest);
	}
	
	void setOnPowerButtonOn(THandlerFunction onPowerButtonOn) {
		this->onPowerButtonOn = std::move(onPowerButtonOn);
	}

    void schedulesToMcu() {
    	if (receivedSchedules()) {
    		//Changed schedules from MQTT server, send to mcu
    		//send the changed array to MCU
    		//per unit |MM HH TT|
    		//55 AA 00 06 00 3A 65 00 00 36|
    		//00 06 28|00 08 1E|1E 0B 1E|1E 0D 1E|00 11 2C|00 16 1E|
    		//00 06 28|00 08 28|1E 0B 28|1E 0D 28|00 11 28|00 16 1E|
    		//00 06 28|00 08 28|1E 0B 28|1E 0D 28|00 11 28|00 16 1E|
    		unsigned char scheduleCommand[64];
    		scheduleCommand[0] = 0x55;
    		scheduleCommand[1] = 0xaa;
    		scheduleCommand[2] = 0x00;
    		scheduleCommand[3] = 0x06;
    		scheduleCommand[4] = 0x00;
    		scheduleCommand[5] = 0x3a;
    		scheduleCommand[6] = schedulesDataPoint;
    		scheduleCommand[7] = 0x00;
    		scheduleCommand[8] = 0x00;
    		scheduleCommand[9] = 0x36;
    		for (int i = 0; i < 54; i++) {
    			scheduleCommand[i + 10] = schedules[i];
    		}
    		commandCharsToSerial(64, scheduleCommand);
    		//notify change
    		this->notifySchedules();
			updateCurrentSchedulePeriod();
			updateTargetTemperature();
			updateModeAndAction();
    	}
    }

    String getFanMode() {
        return (fanMode != nullptr ? fanMode->c_str() : FAN_MODE_NONE);
    }

    byte getFanModeAsByte() {
    	if (fanMode != nullptr) {
    	   	if (fanMode->equalsString(FAN_MODE_AUTO)) {
    	   		return 0x00;
    	   	} else if (fanMode->equalsString(FAN_MODE_HIGH)) {
    	   		return 0x01;
    	   	} else if (fanMode->equalsString(FAN_MODE_MEDIUM)) {
    	   		return 0x02;
    	   	} else if (fanMode->equalsString(FAN_MODE_LOW)) {
    	   		return 0x03;
    	   	} else {
    	   		return 0xFF;
    	   	}
    	} else {
    		return 0xFF;
    	}
    }

    void fanModeToMcu(WProperty* property) {
    	if ((fanMode != nullptr) && (!this->receivingDataFromMcu)) {
    		byte dt = this->getFanModeAsByte();
    		if (dt != 0xFF) {
    			//send to device
    		    //auto:   55 aa 00 06 00 05 67 04 00 01 00
    			//low:    55 aa 00 06 00 05 67 04 00 01 03
    			//medium: 55 aa 00 06 00 05 67 04 00 01 02
    			//high:   55 aa 00 06 00 05 67 04 00 01 01
    			unsigned char deviceOnCommand[] = { 0x55, 0xAA, 0x00, 0x06, 0x00, 0x05,
    			                                    0x67, 0x04, 0x00, 0x01, dt};
    			commandCharsToSerial(11, deviceOnCommand);
    		}
    	}
    }

    String getSystemMode() {
    	return (systemMode != nullptr ? systemMode->c_str() : SYSTEM_MODE_NONE);
    }

    byte getSystemModeAsByte() {
    	if (systemMode != nullptr) {
    		if (systemMode->equalsString(SYSTEM_MODE_COOL)) {
    			return 0x00;
    		} else if (systemMode->equalsString(SYSTEM_MODE_HEAT)) {
    			return 0x01;
    		} else if (systemMode->equalsString(SYSTEM_MODE_FAN)) {
    			return 0x02;
    		} else {
    			return 0xFF;
    		}
    	} else {
    		return 0xFF;
    	}
    }

    void systemModeToMcu(WProperty* property) {
    	if ((systemMode != nullptr) && (!this->receivingDataFromMcu)) {
    		byte dt = this->getSystemModeAsByte();
    		if (dt != 0xFF) {
    			//send to device
    			//cooling:     55 AA 00 06 00 05 66 04 00 01 00
    			//heating:     55 AA 00 06 00 05 66 04 00 01 01
    			//ventilation: 55 AA 00 06 00 05 66 04 00 01 02
    			unsigned char deviceOnCommand[] = { 0x55, 0xAA, 0x00, 0x06, 0x00, 0x05,
    												0x66, 0x04, 0x00, 0x01, dt};
    			commandCharsToSerial(11, deviceOnCommand);
    		}
    	}
        if (systemMode != nullptr) {
            updateCurrentSchedulePeriod();
            updateTargetTemperature();
        }
    }

	bool isMcuInitialized(){
		return this->mcuInitialized;
	}


    void startMcuInitialize() {
        mcuInitialized = false;
        mcuInitializeState = 1;
        writes = {};
        panel = {};
        lastScheduleTime = 0;
        if (actualFloorTemperature && !actualFloorTemperature->isNull()) {
            actualFloorTemperature->setNull();
            actualFloorTemperature->setChanged(); // Clear the former retained reading after resync.
        }
        // Partial edits must use a schedule received from this MCU session.
        schedulesDataPoint = 0;
        currentSchedulePeriod = -1;
        lastScheduleNotify = 0;
        for (bool& ready : receivedStates) ready = false;
        lastMcuAttempt = 0;
        mcuRetryCount = 0;
        notifyState(); // Publish the first complete snapshot even if all DPs match.
        network->log()->warning(F("startMcuInitialize"));
    }

    void mcuInitialize() {
        if (receivingDataFromMcu) return;
        const unsigned long now = wMillis();
        if (mcuInitializeState == 2 || mcuInitializeState == 6) {
            const unsigned long timeout = mcuRetryCount >= 3 ? 30000UL : 3000UL;
            if (now - lastMcuAttempt < timeout) return;
            if (++mcuRetryCount > 3) mcuRetryCount = 0;
            mcuInitializeState = mcuInitializeState == 2 ? 1 : 5;
        }

        // Set the wait state before issuing a query. Logging may service the
        // UART and deliver a reply (or a controller restart) synchronously.
        lastMcuAttempt = now;
        switch (mcuInitializeState) {
        case 1:
        case 3: {
            const bool product = mcuInitializeState == 1;
            // Keep the legacy state numbers. HY08WE skips the 0x02 reply.
            mcuInitializeState = product ? 2 : 5;
            network->log()->notice(product ? F("Query product") : F("Query working mode"));
            byte command[] = {0x55, 0xAA, 0x00, static_cast<byte>(product ? 1 : 2), 0x00, 0x00};
            commandCharsToSerial(sizeof(command), command);
            break;
        }
        case 5:
            mcuInitializeState = 6;
            network->log()->notice(F("Query all DPs"));
            queryAllDPs();
            break;
        case 7:
            mcuInitialized = true;
            mcuInitializeState = 0;
            network->log()->notice(F("MCU ready"));
            updateTargetTemperature();
            updateModeAndAction();
            break;
        default:
            break;
        }
    }

    // Several public properties control the same MCU datapoints. Accumulate
    // requirements without running setters, independent of JSON member order.
    bool planWrite(WProperty* property, const char* text, WWritePlan& plan) override {
        constexpr unsigned On = 1, Off = 2, Auto = 4, Manual = 8, Eco = 16, Normal = 32;
        constexpr unsigned Heat = 64, Cool = 128, Fan = 256;
        const bool bac = getThermostatModel() == MODEL_BAC_002_ALW;
        unsigned flags = plan.flags;
        if (property == targetTemperature) {
            plan.last = property;
            flags |= Manual;
        } else if (property->isReadOnly()) return false;
        else if (property == deviceOn) flags |= !strcasecmp(text, "true") ? On : Off;
        else if (property == ecoMode) flags |= !strcasecmp(text, "true") ? Eco : Normal;
        else if (property == schedulesMode) flags |= !strcmp(text, SCHEDULES_MODE_AUTO) ? Auto : Manual;
        else if (property == mode || property == systemMode) {
            const bool off = !strcmp(text, MODE_OFF);
            if (property == mode) flags |= off ? Off : On;
            if (!off) {
                if (!bac) flags |= !strcmp(text, MODE_AUTO) ? Auto : Manual;
                else flags |= !strcmp(text, MODE_HEAT) ? Heat : !strcmp(text, MODE_COOL) ? Cool : Fan;
            }
        } else if (property == holdState || property == preset) {
            // A preset command is ignored by an unpowered thermostat.
            if (property == preset) {
                if (!deviceOn->getBoolean()) return false;
                flags |= On;
            }
            if (!strcmp(text, HOLD_STATE_ECO) || !strcmp(text, PRESET_AWAY)) flags |= Eco;
            else {
                flags |= Normal;
                if (!strcmp(text, HOLD_STATE_SCHEDULER)) flags |= Auto;
                else if (!strcmp(text, HOLD_STATE_MANUAL) || (bac && property == preset)) flags |= Manual;
            }
        }
        plan.flags = static_cast<uint16_t>(flags);
        const unsigned system = flags & (Heat | Cool | Fan);
        plan.ready = !plan.last || (!targetTemperature->isReadOnly() || (flags & Normal));
        // The first three pairs occupy adjacent bits. Reject both members
        // of any pair, multiple system modes, or an ECO setpoint.
        return !(flags & (flags >> 1U) & (On | Auto | Eco)) &&
               !(system & (system - 1)) && !(plan.last && (flags & Eco));
    }

    bool acceptsCommands() override {
        return getThermostatModel() < COUNT_DEVICE_MODELS && !writes.failed &&
               (network->isDebug() || controllerReady());
    }

    bool isDeviceStateComplete() override {
        return !writes.pending() && acceptsCommands();
    }

    void toJsonValues(WJson* json, WPropertyVisibility visibility) override {
        WDevice::toJsonValues(json, visibility);
        if (visibility == MQTT)
            json->propertyString("actionSource", isSupportingHeatingRelay() || isSupportingCoolingRelay() ?
                                  "gpio" : "estimate");
    }

    bool controllerReady() {
        return mcuInitialized && wMillis() - lastMcuReceived <= 60000UL && receivedRequiredReports();
    }

    bool receivedRequiredReports() {
        for (unsigned i = 0; i < STATE_COMPLETE; ++i)
            if (!receivedStates[i]) return false;
        return getThermostatModel() != MODEL_BAC_002_ALW ||
            (receivedStates[STATE_COMPLETE] && receivedStates[STATE_COMPLETE + 1]);
    }

    byte getSchedulesDayOffset() {
        // A legacy byte such as 0xff would add 255 days to the MCU date.
        // Use the default week without rewriting the saved image.
        const byte days = schedulesDayOffset->getByte();
        return days < 7 ? days : 0;
    }

    // Discovery templates contain only %s fields. Escape directly into the final
    // packet so a reconnect does not require a second payload-sized allocation.
    bool writeDiscoveryTemplate(WStringStream& output, PGM_P format,
                                std::initializer_list<const char*> values) {
        WJson json(&output);
        auto value = values.begin();
        while (const char c = pgm_read_byte(format++)) {
            if (c != '%') {
                if (!output.write(static_cast<uint8_t>(c))) return false;
                continue;
            }
            if (pgm_read_byte(format++) != 's' || value == values.end() || !*value) return false;
            json.streamPrintQuoted(&output, *value++);
            if (output.overflowed()) return false;
        }
        return value == values.end() && !output.overflowed();
    }

    String discoveryId(const char* suffix) {
        const char* configured = network->getIdx();
        bool valid = configured && *configured;
        for (const char* p = configured; valid && *p; ++p) {
            const char c = *p;
            valid = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '_' || c == '-';
        }
        // Select the identity before allocating: a failed copy must not create a second entity.
        String id = valid ? String(configured) : network->getMacAddress();
        if (!valid) id.replace(":", "");
        if (!id.length() || !id.concat(suffix)) return String();
        return id;
    }

	bool sendMqttHassAutodiscover(bool removeDiscovery){
		if (!hasDevicesWithHassAutodiscoverSupport()) return true;
        bool sent = removeDiscovery || publishMcuAvailability(true);
		network->log()->notice(F("sendMqttHassAutodiscover-%s"), (removeDiscovery ? "remove" : "add"));
        // Discovery runs on the sketch loop. Reuse the normal state buffer
        // and allocate extra space only for an unusually long climate payload.
        WStringStream& buffer = *network->getMQTTResponseStream();
        auto publishConfig = [&](const char* component, const String& id, WStringStream& output) {
            String topic;
            if (!id.length() || output.overflowed() || !topic.concat(F("homeassistant/")) ||
                !topic.concat(component) || !topic.concat("/") || !topic.concat(id) ||
                !topic.concat(F("/config"))) return false;
            return network->publishMqtt(topic.c_str(), &output, true);
        };
        String id = discoveryId("_climate");
        const bool heating = getThermostatModel() == MODEL_BHT_002_GBLW;
        const bool cooling = getThermostatModel() == MODEL_BAC_002_ALW;
        String firmware, mac;
        if (!removeDiscovery) {
            firmware = network->getFirmwareVersion();
            mac = network->getMacAddress();
            if (!firmware.length() || !mac.length()) return false;
            if (heating || cooling) {
                const String name = network->getApplicationName();
                const String ip = network->getDeviceIp().toString();
                if (!name.length() || !ip.length()) return false;
                char precision[6];
                dtostrf(getTemperaturePrecision(), 3, 1, precision);
                auto climate = [&](WStringStream& output) {
                    return writeDiscoveryTemplate(output, DISCOVERY_CLIMATE,
                        {id.c_str(), firmware.c_str(), mac.c_str(), network->getIdx(), name.c_str(),
                         firmware.c_str(), ip.c_str(), network->getMqttTopic()}) &&
                        writeDiscoveryTemplate(output, DISCOVERY_MCU_AVAILABLE, {}) &&
                        writeDiscoveryTemplate(output, DISCOVERY_CLIMATE_STATE, {}) &&
                        writeDiscoveryTemplate(output, heating ? DISCOVERY_HEAT : DISCOVERY_FAN_COIL, {precision, precision});
                };
                if (climate(buffer)) {
                    sent = publishConfig("climate", id, buffer) && sent;
                } else {
                    if (!buffer.overflowed()) return false;
                    WStringStream large(SIZE_JSON_PACKET - 128);
                    if (!climate(large)) return false;
                    sent = publishConfig("climate", id, large) && sent;
                }
            }
        }
        if (removeDiscovery || (!heating && !cooling)) sent = publishConfig("climate", id, buffer) && sent;

        // Keep the table in flash. Only one row is needed on the stack, even
        // when publishing discovery over a slow broker connection.
        struct Entity {
            const char* component;
            const char* suffix;
            const char* name;
            PGM_P availability;
            PGM_P format;
            const char* switchProperty;
        };
        // All pointers must be constant expressions. In particular PSTR()
        // inside this initializer can produce first-use stores to flash.
        static constexpr Entity entities[] PROGMEM = {
            {"sensor", "_sensor", "Temperature", DISCOVERY_MCU_AVAILABLE, DISCOVERY_SENSOR, nullptr},
            {"sensor", "_floorsensor", "Temperature Floor", DISCOVERY_MCU_AVAILABLE, DISCOVERY_SENSORFLOOR, nullptr},
            {"sensor", "_rssi", "WiFi RSSI", DISCOVERY_WIFI_AVAILABLE, DISCOVERY_SENSORRSSI, nullptr},
            {"sensor", "_ip", "IP", DISCOVERY_WIFI_AVAILABLE, DISCOVERY_SENSORIP, nullptr},
            {"switch", "_keypad_lock", "Keypad lock", DISCOVERY_MCU_AVAILABLE, DISCOVERY_LOCK_ICON, "locked"},
            {"switch", "_resume_schedule", "Resume schedule at next period", DISCOVERY_MCU_AVAILABLE,
                DISCOVERY_CONFIG, PROP_SWITCHBACKTOAUTO},
            {"binary_sensor", "_mcu", "MCU connection", DISCOVERY_DIAGNOSTIC, DISCOVERY_MCU, nullptr},
            {"sensor", "_reset_reason", "Reset reason", DISCOVERY_DIAGNOSTIC, DISCOVERY_RESET, nullptr},
            {"sensor", "_free_heap", "Free heap", DISCOVERY_DIAGNOSTIC, DISCOVERY_HEAP, nullptr}
        };
        for (const auto& row : entities) {
            Entity entity;
            memcpy_P(&entity, &row, sizeof(entity));
            buffer.flush();
            id = discoveryId(entity.suffix);
            const bool missingFloor = entity.format == DISCOVERY_SENSORFLOOR && !(heating && floorConfigured);
            if (!removeDiscovery && !missingFloor) {
                if (!writeDiscoveryTemplate(buffer, DISCOVERY_ENTITY,
                        {entity.name, id.c_str(), firmware.c_str(), mac.c_str(), network->getMqttTopic()}) ||
                    (entity.availability == DISCOVERY_DIAGNOSTIC && !writeDiscoveryTemplate(buffer, DISCOVERY_WIFI_AVAILABLE, {})) ||
                    !writeDiscoveryTemplate(buffer, entity.availability, {}) ||
                    !writeDiscoveryTemplate(buffer, entity.format, {})) return false;
                if (entity.switchProperty && !writeDiscoveryTemplate(buffer, DISCOVERY_SWITCH,
                        {entity.switchProperty, entity.switchProperty})) return false;
            }
            sent = publishConfig(entity.component, id, buffer) && sent;
        }
		return sent;
	}

protected:

    byte getThermostatModel() {
        return activeThermostatModel;
    }

    bool isSupportingHeatingRelay() {
        return supportingHeatingRelay;
    }

    bool isSupportingCoolingRelay() {
        return supportingCoolingRelay;
    }

    void configureSensors(byte flags) {
        floorConfigured = flags & BECABITS1_FLOORSENSOR;
        // Use exact wire units. A floating-point reciprocal truncated to an
        // integer can turn a tenth-degree configuration into nine units per °C.
        temperatureScale = (flags & BECABITS1_TEMP_01) ? 10 : (flags & BECABITS1_TEMP_10) ? 1 : 2;
    }

    double getTemperaturePrecision() {
        return 1.0 / temperatureScale;
	}
	double getTemperatureFactor() {
        return temperatureScale;
	}

private:
    WClock *wClock;
    int receiveIndex;
    int commandLength;
	unsigned long lastHeartBeat;
	unsigned long lastTimeRequested;
	unsigned long lastTimeSent;
    unsigned char receivedCommand[1024];
    boolean receivingDataFromMcu;
    bool recoveredHeader = false;
    double targetTemperatureManualMode;
    WProperty* deviceOn;
    WProperty* state;
    WProperty* targetTemperature;
    WProperty* actualTemperature;
    WProperty* actualFloorTemperature = nullptr;
	WProperty* mode;
	WProperty* preset;
	WProperty* action;
	WProperty* schedulesMode;
	WProperty* holdState;
    WProperty* systemMode;
    WProperty* fanMode = nullptr;
    WProperty* ecoMode;
    WProperty* locked;
	WProperty *becaBits1;
    byte schedules[54]{};
    bool receivedStates[STATE_COMPLETE + 2]{}; // Common reports, then BAC system mode and fan speed.
    byte schedulesDataPoint;
    byte activeThermostatModel;
    WProperty* thermostatModel;
    bool supportingHeatingRelay = false;
    bool supportingCoolingRelay = false;
	WProperty *deadzoneTemp;
    byte temperatureScale;
    bool floorConfigured;
	WProperty *switchBackToAuto;
    WProperty* schedulesDayOffset;
	WProperty *mcuId;
    THandlerFunction onConfigurationRequest;
	THandlerFunction onPowerButtonOn;
    unsigned long lastScheduleNotify, lastLongLoop;
    uint32_t lastScheduleTime = 0;
    bool schedulesChanged;
	int currentSchedulePeriod;
	bool timeIsRequested, timeIsRequestedLocaltime, timeIsRequestedSendZeroSecs;

    bool mcuInitialized;
    int mcuInitializeState;
    unsigned long lastSerialByte = 0;
    unsigned long lastMcuReceived = 0;
    WMcuWrites writes;
    WPanelReports panel;
    unsigned long lastMcuAttempt = 0;
    unsigned mcuRetryCount = 0;
    int lastMcuAvailability = -1;



    int getIndex(unsigned char c) {
	const unsigned char HEX_DIGITS[] = { '0', '1', '2', '3', '4', '5', '6', '7', '8',
    			'9', 'a', 'b', 'c', 'd', 'e', 'f' };
    	int result = -1;
    	for (int i = 0; i < 16; i++) {
    		if (c == HEX_DIGITS[i]) {
    			result = i;
    			break;
    		}
    	}
    	return result;
    }

	void logIncomingCommand(const char * message, int logLevel=LOG_LEVEL_TRACE){
		if (!network->log()->isEnabled(logLevel)) return;
		network->log()->printLevel(logLevel, F("MCU: %s;%s"), message,
		this->getIncomingCommandAsString().c_str());
	}

    static int32_t decodeMcuValue(const unsigned char* bytes) {
        const uint32_t value = (static_cast<uint32_t>(bytes[0]) << 24U) |
            (static_cast<uint32_t>(bytes[1]) << 16U) | (static_cast<uint32_t>(bytes[2]) << 8U) | bytes[3];
        return value <= INT32_MAX ? static_cast<int32_t>(value) : -1 - static_cast<int32_t>(~value);
    }

    bool updateReportedTemperature(bool external) {
        WProperty* reading = external ? actualFloorTemperature : actualTemperature;
        if (!reading) return false;
        const int32_t raw = external ? panel.floor : panel.temperature;
        if (panel.valid(raw, external)) {
            const double degrees = raw / getTemperatureFactor();
            if (reading->equalsDouble(degrees)) return false;
            reading->setDouble(degrees);
        } else {
            if (reading->isNull()) return false;
            reading->setNull();
            reading->setChanged();
            if (!external) updateRelaySimulation();
        }
        return true;
    }

    bool applyDataPoint(byte id, byte type, const byte* value, unsigned length,
                        bool& changed) {
        enum : byte { Raw = 0, Boolean = 1, Value = 2, Enum = 4 };
        bool newB;
        double newValue;
        auto logPoint = [&](const char* label, int level) {
            if (length + 4 == static_cast<unsigned>(commandLength)) logIncomingCommand(label, level);
        };
        switch (id) {
        case 0x01:
            if (type == Boolean && length == 1 && value[0] <= 1) {
                //device On/Off
                //55 aa 00 06 00 05 01 01 00 01 00|01
                newB = (value[0] == 0x01);
                changed = newB != deviceOn->getBoolean();
                deviceOn->setBoolean(newB);
                receivedStates[0] = true;
                logPoint("deviceOn_x01", (changed ? LOG_LEVEL_TRACE : LOG_LEVEL_VERBOSE));
                if (changed && newB && onPowerButtonOn) onPowerButtonOn();
                return true;
            }
            break;
        case 0x02:
            if (type == Value && length == 4) {
                //target Temperature for manual mode
                //e.g. 24.5C: 55 aa 01 07 00 08 02 02 00 04 00 00 00 31
                newValue = decodeMcuValue(value) / getTemperatureFactor();
                // The BHT panel's installer menu can raise its maximum to 45 °C.
                const bool heating = getThermostatModel() == MODEL_BHT_002_GBLW;
                if (newValue < 5.0 || newValue > (heating ? 45.0 : 35.0)) break;
                changed = !WProperty::isEqual(targetTemperatureManualMode, newValue, 0.01);
                targetTemperatureManualMode = newValue;
                if (changed) updateTargetTemperature();
                receivedStates[1] = true;
                logPoint("targetTemperature_x02", (changed ? LOG_LEVEL_TRACE : LOG_LEVEL_VERBOSE));
                return true;
            }
            break;

        case 0x04:
            if (type == Enum && length == 1 && value[0] <= 1) {
                //manualMode?
                newB = (value[0] == 0x01);
                changed = !schedulesMode->equalsString(newB ? SCHEDULES_MODE_OFF : SCHEDULES_MODE_AUTO);
                schedulesMode->setString(newB ? SCHEDULES_MODE_OFF : SCHEDULES_MODE_AUTO);
                if (changed){
                    holdFromScheduler();
                    updateCurrentSchedulePeriod();
                    updateTargetTemperature();
                    updateModeAndAction();
                }
                receivedStates[2] = true;
                logPoint("manualMode_x04", (changed ? LOG_LEVEL_TRACE : LOG_LEVEL_VERBOSE));
                return true;
            }
            break;
        case 0x05:
            if (type == Boolean && length == 1 && value[0] <= 1) {
                //ecoMode
                newB = (value[0] == 0x01);
                changed = newB != ecoMode->getBoolean();
                ecoMode->setBoolean(newB);
                receivedStates[3] = true;
                logPoint("ecoMode_x05", (changed ? LOG_LEVEL_TRACE : LOG_LEVEL_VERBOSE));
                return true;
            }
            break;
        case 0x06:
            if (type == Boolean && length == 1 && value[0] <= 1) {
                //locked
                newB = (value[0] == 0x01);
                changed = newB != locked->getBoolean();
                locked->setBoolean(newB);
                receivedStates[4] = true;
                logPoint("locked_x06", (changed ? LOG_LEVEL_TRACE : LOG_LEVEL_VERBOSE));
                return true;
            }
            break;
        case 0x65: //MODEL_BHT_002_GBLW
        case 0x68: //MODEL_BAC_002_ALW
            if (type == Raw && length == sizeof(schedules)) {
                // Known BHTs use 0x68 for a boolean. For unrecognised variants
                // learn the first valid program ID and keep it for this session.
                if ((panel.knownBht && id != 0x65) ||
                    (schedulesDataPoint && schedulesDataPoint != id)) break;
                //schedules 0x65 at heater model, 0x68 at fan model, example
                //55 AA 00 06 00 3A 65 00 00 36
                //00 07 28 00 08 1E 1E 0B 1E 1E 0D 1E 00 11 2C 00 16 1E
                //00 06 28 00 08 28 1E 0B 28 1E 0D 28 00 11 28 00 16 1E
                //00 06 28 00 08 28 1E 0B 28 1E 0D 28 00 11 28 00 16 1E
                const double factor = getTemperatureFactor();
                const double minimum = 5.0 * factor;
                const double maximum = (getThermostatModel() == MODEL_BHT_002_GBLW ? 45.0 : 35.0) * factor;
                if (!validSchedulesOrder(value)) break;
                bool valid = true;
                for (unsigned i = 0; i < 54; i += 3) {
                    const byte temperature = value[i + 2];
                    if (temperature < minimum || temperature > maximum) {
                        valid = false;
                        break;
                    }
                }
                if (!valid) break;
                if (writes.observe(id, type)) changed = true;
                    // A restart invalidates the slot even when the MCU returns
                    // exactly the same bytes. Recalculate before publishing.
                    const bool scheduleChanged = !schedulesDataPoint || changed ||
                        memcmp(schedules, value, sizeof(schedules)) != 0;
                    schedulesDataPoint = id;
                logPoint(getThermostatModel() == MODEL_BHT_002_GBLW ? "schedules_x65" : "schedules_x68", (scheduleChanged ? LOG_LEVEL_TRACE : LOG_LEVEL_VERBOSE));
                if (scheduleChanged){
                    memcpy(schedules, value, sizeof(schedules));
                    notifySchedules();
                    updateCurrentSchedulePeriod();
                    updateTargetTemperature();
                    updateModeAndAction();
                }
                return true;
            } else if (id == 0x68 && type == Boolean && length == 1 && value[0] <= 1) {
                panel.floorFlag = static_cast<int8_t>(value[0]);
                // Distinct from the raw BAC schedule. Keep the advisory flag visible in the log.
                logPoint("boolean_x68", LOG_LEVEL_VERBOSE);
                return true;
            }
            break;
        case 0x03:
        case 0x66:
            if (type == Value && length == 4) {
                const bool external = id == 0x66;
                const int32_t raw = decodeMcuValue(value);
                (external ? panel.floor : panel.temperature) = raw;
                if (!external) receivedStates[5] = true;
                changed = updateReportedTemperature(external);
                logPoint(external ? "actualFloorTemperature_x66" : "actualTemperature_x03",
                         changed ? LOG_LEVEL_TRACE : LOG_LEVEL_VERBOSE);
                return true;
            } else if (id == 0x66 && type == Enum && length == 1) {
                //MODEL_BAC_002_ALW - systemMode
                //cooling:     55 AA 00 06 00 05 66 04 00 01 00
                //heating:     55 AA 00 06 00 05 66 04 00 01 01
                //ventilation: 55 AA 00 06 00 05 66 04 00 01 02
                if (!systemMode || value[0] > 2) break;
                receivedStates[STATE_COMPLETE] = true;
                changed = value[0] != getSystemModeAsByte();
                systemMode->setString(value[0] == 0 ? SYSTEM_MODE_COOL :
                                      value[0] == 1 ? SYSTEM_MODE_HEAT : SYSTEM_MODE_FAN);
                logPoint("systemMode_x66", (changed ? LOG_LEVEL_TRACE : LOG_LEVEL_VERBOSE));
                return true;
            }
            break;
        case 0x67:
            if (type == Enum && length == 1) {
                //fanSpeed
                //auto   - 55 aa 01 07 00 05 67 04 00 01 00
                //low    - 55 aa 01 07 00 05 67 04 00 01 03
                //medium - 55 aa 01 07 00 05 67 04 00 01 02
                //high   - 55 aa 01 07 00 05 67 04 00 01 01
                if (fanMode != nullptr) {
                    if (value[0] > 3) break;
                    receivedStates[STATE_COMPLETE + 1] = true;
                    changed = value[0] != getFanModeAsByte();
                    switch (value[0]) {
                    case 0x00 :
                        fanMode->setString(FAN_MODE_AUTO);
                        break;
                    case 0x03 :
                        fanMode->setString(FAN_MODE_LOW);
                        break;
                    case 0x02 :
                        fanMode->setString(FAN_MODE_MEDIUM);
                        break;
                    case 0x01 :
                        fanMode->setString(FAN_MODE_HIGH);
                        break;
                    default:
                        // Unsupported MCU fan modes retain the last accepted value.
                        break;
                    }
                }
                if (!fanMode) panel.sensor = value[0];
                logPoint(fanMode ? "fanSpeed_x67" : "enum_x67", (changed ? LOG_LEVEL_TRACE : LOG_LEVEL_VERBOSE));
                return true;
            }
            break;
        default:
            // Unsupported data points retain the unknown-command path.
            break;
        }
        return false;
    }

    bool applyDataPoints(unsigned long now) {
        const byte* const first = receivedCommand + 6;
        const byte* const end = first + commandLength;
        if (first == end) return false;

        // Validate every span first. Unknown but well-formed DPs must not
        // discard neighbours we recognise, even on a different panel version.
        for (const byte* dp = first; dp < end;) {
            if (end - dp < 4) return false;
            const unsigned length = dp[2] * 256U + dp[3];
            if (length > static_cast<unsigned>(end - dp - 4)) return false;
            dp += 4 + length;
        }

        bool known = true, stateChanged = false;
        for (const byte* dp = first; dp < end;) {
            const unsigned length = dp[2] * 256U + dp[3];
            bool changed = false;
            if (applyDataPoint(dp[0], dp[1], dp + 4, length, changed)) {
                lastMcuReceived = now;
                // Raw programs are confirmed in applyDataPoint before the
                // active slot is recomputed. Other DPs confirm here.
                if (dp[1] && writes.observe(dp[0], dp[1])) changed = true;
                stateChanged |= changed;
            } else known = false;
            dp += 4 + length;
        }
        if (mcuInitializeState == 6 && receivedRequiredReports()) mcuInitializeState = 7;
        if (stateChanged) notifyState();
        if (known && first[2] * 256 + first[3] + 4 != commandLength)
            logIncomingCommand("combined status", LOG_LEVEL_TRACE);
        return known;
    }

    bool dispatchMcuFrame(unsigned long now) {
        const byte version = receivedCommand[2];
        if (receivedCommand[0] != 0x55 || receivedCommand[1] != 0xaa ||
                (version != 0 && version != 1 && version != 3)) return false;
        const byte command = receivedCommand[3];
        const byte* data = receivedCommand + 6;
        switch (command) {
        case 0x00:
            // An echo of our TX has a valid checksum too. Only an accepted
            // heartbeat or a status report proves controller liveness.
            if (commandLength != 1 || data[0] > 1) return false;
            lastMcuReceived = now;
            if (data[0] == 0) startMcuInitialize();
            return true;
        case 0x01: {
            if (commandLength < 5) return false;
            char product[33];
            const unsigned len = commandLength > 32 ? 32U : static_cast<unsigned>(commandLength);
            memcpy(product, data, len);
            product[len] = 0;
            panel.identify(product, getThermostatModel() == MODEL_BHT_002_GBLW);
            mcuId->setString(product);
            if (panel.knownBht) {
                // Some panels push data before the product response.
                if (receivedStates[5]) updateReportedTemperature(false);
                if (actualFloorTemperature && !actualFloorTemperature->isNull()) updateReportedTemperature(true);
                if (schedulesDataPoint == 0x68) {
                    schedulesDataPoint = 0;
                    updateCurrentSchedulePeriod();
                }
            }
            if (mcuInitializeState == 2) mcuInitializeState = 3;
            network->log()->notice(F("Product ID: '%s'"), product);
            return true;
        }
        case 0x02:
            return true; // Optional working-mode reply. Some panels never send one.
        case 0x03:
            return commandLength == 0;
        case 0x04:
        case 0x05:
            if (command == 0x04 ? commandLength != 0 : (commandLength != 1 || data[0] > 1)) return false;
            if (onConfigurationRequest) {
                byte ack[] = {0x55, 0xAA, 0x00, command, 0x00, 0x00};
                commandCharsToSerial(sizeof(ack), ack);
                onConfigurationRequest();
            }
            return true;
        case 0x07:
            // Legacy EEPROM can contain an unknown profile. The same DP can
            // mean floor temperature or system mode. Leave control with the
            // panel and keep setup available until a valid profile boots.
            if (getThermostatModel() >= COUNT_DEVICE_MODELS) return true;
            return applyDataPoints(now);
        case 0x0C:
        case 0x1C:
            if (commandLength) return false;
            sendActualTimeToBeca(command == 0x1C);
            lastTimeRequested = now;
            return true;
        default:
            return false;
        }
    }

    void processSerialCommand(unsigned long now) {
        if (commandLength < 0 || commandLength > static_cast<int>(sizeof(receivedCommand)) - 7) return;
        receivingDataFromMcu = true;
        if (!dispatchMcuFrame(now)) logIncomingCommand("unknown", LOG_LEVEL_WARNING);
        receivingDataFromMcu = false;
    }
    void deviceOnToMcu(WProperty* property) {
        lastScheduleTime = 0;
    	if (!this->receivingDataFromMcu) {
       		//55 AA 00 06 00 05 01 01 00 01 01
       		byte dt = (this->deviceOn->getBoolean() ? 0x01 : 0x00);
       		unsigned char deviceOnCommand[] = { 0x55, 0xAA, 0x00, 0x06, 0x00, 0x05,
       		                                    0x01, 0x01, 0x00, 0x01, dt};
       		commandCharsToSerial(11, deviceOnCommand);
       		//notifyState();
     	}
        updateRelaySimulation();
    }
    // DP 0x02 is the stored manual setpoint. It says nothing about the
    // installer's ECO target. AUTO needs a known program and local clock.
    void updateTargetTemperature() {
        const bool eco = ecoMode->getBoolean();
        const bool scheduled = schedulesMode->equalsString(SCHEDULES_MODE_AUTO);
        targetTemperature->setReadOnly(eco);
        if (eco || (scheduled && currentSchedulePeriod < 0)) {
            if (!targetTemperature->isNull()) {
                targetTemperature->setNull();
                targetTemperature->setChanged();
                notifyState();
            }
        } else {
            const double value = scheduled ? schedules[currentSchedulePeriod + 2] / getTemperatureFactor()
                                           : targetTemperatureManualMode;
            targetTemperature->setSuppressOnChange();
            targetTemperature->setDouble(value);
        }
        updateRelaySimulation();
    }
    WSchedule::Time scheduleTime() {
        return {(wClock->getWeekDay() + getSchedulesDayOffset()) % 7U,
                60U * wClock->getHours() + wClock->getMinutes()};
    }

    WSchedule::Next nextResumePeriod() {
        if (!receivedSchedules() || !wClock->isValidTime() || currentSchedulePeriod < 0) return {};
        return WSchedule::followingPeriod(schedules, scheduleTime());
    }
    void updateCurrentSchedulePeriod(unsigned long elapsedMs = 0) {
        if (receivedSchedules() && wClock->isValidTime()) {
            const int newPeriod = WSchedule::schedulePeriodAt(schedules, scheduleTime());
            const uint32_t previous = lastScheduleTime;
            const bool manual = deviceOn->getBoolean() && !ecoMode->getBoolean() &&
                                schedulesMode->equalsString(SCHEDULES_MODE_OFF);
            lastScheduleTime = manual ? wClock->sampledLocalTime() : 0;
            if (currentSchedulePeriod == newPeriod) return;

            // Only the periodic tick supplies elapsed time. Edits, MCU sync and
            // clock jumps rebase the active slot without ending a manual hold.
            const uint32_t advance = lastScheduleTime - previous;
            const bool resume = currentSchedulePeriod >= 0 && previous && manual && elapsedMs &&
                advance && advance <= elapsedMs / 1000UL + 1 && !receivingDataFromMcu &&
                switchBackToAuto->getBoolean();
            currentSchedulePeriod = newPeriod;
            if (resume) {
                schedulesMode->setString(SCHEDULES_MODE_AUTO);
            } else {
                updateTargetTemperature();
			}
    	} else {
            lastScheduleTime = 0;
            if (currentSchedulePeriod >= 0) {
                currentSchedulePeriod = -1;
                updateTargetTemperature();
            }
    	}
    }

    void onChangeTargetTemperature(WProperty* property) {
        if (ecoMode->getBoolean()) { updateTargetTemperature(); return; }
        const bool automatic = schedulesMode->equalsString(SCHEDULES_MODE_AUTO);
        const double requested = property->getDouble();
        if (automatic || (schedulesMode->equalsString(SCHEDULES_MODE_OFF) &&
                !WProperty::isEqual(targetTemperatureManualMode, requested, 0.01))) {
            // The mode callback refreshes the target. Preserve the request first.
            targetTemperatureManualMode = requested;
            if (automatic) schedulesMode->setString(SCHEDULES_MODE_OFF);
            targetTemperatureManualModeToMcu();
        }
        updateRelaySimulation();
    }
    void targetTemperatureManualModeToMcu() {
    	if (!this->receivingDataFromMcu) {
            if (network->log()->isEnabled(LOG_LEVEL_NOTICE))
                network->log()->notice(F("Set target Temperature (manual mode) to %s"), String(targetTemperatureManualMode).c_str());
    	    //55 AA 00 06 00 08 02 02 00 04 00 00 00 2C
			const uint32_t value = static_cast<uint32_t>(round(targetTemperatureManualMode * getTemperatureFactor()));
    	    unsigned char setTemperatureCommand[] = { 0x55, 0xAA, 0x00, 0x06, 0x00, 0x08,
    	    		0x02, 0x02, 0x00, 0x04,
                    static_cast<byte>(value >> 24U), static_cast<byte>(value >> 16U),
                    static_cast<byte>(value >> 8U), static_cast<byte>(value)};
    	    commandCharsToSerial(14, setTemperatureCommand);
    	}
    }

	void onChangeActualTemperature(WProperty *property) {
		updateRelaySimulation();
	}

	void updateRelaySimulation() {
        if (!actualTemperature || !targetTemperature || !deadzoneTemp) return;
        // A wired input owns state. Never replace its reading with a guess.
        if (!isSupportingHeatingRelay() && !isSupportingCoolingRelay()) {
            const char* next = STATE_OFF;
            if (deviceOn->getBoolean() && !actualTemperature->isNull() && !targetTemperature->isNull()) {
                const bool heat = getThermostatModel() == MODEL_BHT_002_GBLW ||
                                  (systemMode && systemMode->equalsString(SYSTEM_MODE_HEAT));
                const bool fan = systemMode && systemMode->equalsString(SYSTEM_MODE_FAN);
                if (heat || fan || (systemMode && systemMode->equalsString(SYSTEM_MODE_COOL))) {
                    // Fan and cooling share a demand direction. Neither can
                    // inherit heating hysteresis, or vice versa.
                    const char* active = heat ? STATE_HEATING : (fan ? STATE_FAN : STATE_COOLING);
                    const double delta = targetTemperature->getDouble() - actualTemperature->getDouble();
                    const double demand = heat ? delta : -delta;
                    const bool running = heat ? state->equalsString(STATE_HEATING) :
                        state->equalsString(STATE_COOLING) || state->equalsString(STATE_FAN);
                    if (demand >= deadzoneTemp->getByte() || (demand > 0 && running))
                        next = active;
                }
            }
            // Without a physical input or a known setpoint there is no
            // evidence for either heating or idle.
            if (deviceOn->getBoolean() && (actualTemperature->isNull() || targetTemperature->isNull()))
                next = nullptr;
            state->setString(next);
        }
        updateModeAndAction();
	}

    void schedulesModeToMcu(WProperty* property) {
    	if (!this->receivingDataFromMcu) {
        	//55 AA 00 06 00 05 04 04 00 01 01
        	byte dt = (schedulesMode->equalsString(SCHEDULES_MODE_OFF) ? 0x01 : 0x00);
        	unsigned char deviceOnCommand[] = { 0x55, 0xAA, 0x00, 0x06, 0x00, 0x05,
        	                                    0x04, 0x04, 0x00, 0x01, dt};
        	commandCharsToSerial(11, deviceOnCommand);
			if (!schedulesMode->equalsString(SCHEDULES_MODE_OFF) && !schedulesMode->equalsString(SCHEDULES_MODE_AUTO)){
				// correct to valid value
				this->schedulesMode->setString(SCHEDULES_MODE_AUTO);
			}
			holdStateRequest(property);
			updateCurrentSchedulePeriod();
			updateTargetTemperature();
			updateModeAndAction();
        }
    }

	void holdStateToScheduleMode(WProperty* property) {
		if (holdState->equalsString(HOLD_STATE_MANUAL)){
			this->ecoMode->setBoolean(false);
			this->schedulesMode->setString(SCHEDULES_MODE_OFF);
		} else if (holdState->equalsString(HOLD_STATE_SCHEDULER)){
			this->ecoMode->setBoolean(false);
			this->schedulesMode->setString(SCHEDULES_MODE_AUTO);
		} else if (holdState->equalsString(HOLD_STATE_OFF)){
			this->ecoMode->setBoolean(false);
		} else if (holdState->equalsString(HOLD_STATE_ECO)){
			this->ecoMode->setBoolean(true);
		} else {
			// correct to valid value
			this->ecoMode->setBoolean(false);
			this->holdState->setString(HOLD_STATE_SCHEDULER);
			this->schedulesMode->setString(SCHEDULES_MODE_AUTO);
		}
	}

    void holdStateRequest(WProperty*) {
        holdFromScheduler();
    }

    void holdFromScheduler() {
        holdState->setSuppressOnChange();
        holdState->setString(ecoMode->getBoolean() ? HOLD_STATE_ECO :
                             schedulesMode->equalsString(SCHEDULES_MODE_OFF) ? HOLD_STATE_MANUAL :
                             HOLD_STATE_SCHEDULER);
    }
    void ecoModeToMcu(WProperty* property) {
        lastScheduleTime = 0;
       	if (!this->receivingDataFromMcu) {
       		//55 AA 00 06 00 05 05 01 00 01 01
       		byte dt = (this->ecoMode->getBoolean() ? 0x01 : 0x00);
       		unsigned char deviceOnCommand[] = { 0x55, 0xAA, 0x00, 0x06, 0x00, 0x05,
       		                                    0x05, 0x01, 0x00, 0x01, dt};
       		commandCharsToSerial(11, deviceOnCommand);
       	}
        holdFromScheduler();
        updateTargetTemperature();
    }
    void modeToMcu(WProperty* property) {
        // Power callbacks recompute mode in place. Snapshot only the choices
        // before calling them, without copying a String on every command.
        const bool off = property->equalsString(MODE_OFF);
        if (getThermostatModel() == MODEL_BHT_002_GBLW) {
            const bool automatic = property->equalsString(MODE_AUTO);
            if (!off && !automatic && !property->equalsString(MODE_HEAT)) return;
            deviceOn->setBoolean(!off);
            // Powering down must not rewrite the schedule selector.
            if (!off) schedulesMode->setString(automatic ? SCHEDULES_MODE_AUTO : SCHEDULES_MODE_OFF);
        } else {
            // BAC exposes the scheduler as a preset, not as an HVAC mode.
            const char* system = property->equalsString(MODE_HEAT) ? SYSTEM_MODE_HEAT :
                property->equalsString(MODE_COOL) ? SYSTEM_MODE_COOL :
                property->equalsString(MODE_FAN) ? SYSTEM_MODE_FAN : nullptr;
            if (!off && !system) return;
            deviceOn->setBoolean(!off);
            if (system) systemMode->setString(system);
        }
        updateRelaySimulation();
    }
	void presetToMcu(WProperty* property) {
		if (this->mode->equalsString(MODE_OFF)){
			//noop
		} else if (this->preset->equalsString(PRESET_AWAY)){
			this->ecoMode->setBoolean(true);
		} else if (getThermostatModel() == MODEL_BAC_002_ALW && this->preset->equalsString(PRESET_SCHEDULER)){
			this->ecoMode->setBoolean(false);
			this->schedulesMode->setString(SCHEDULES_MODE_AUTO);
			this->holdState->setString(HOLD_STATE_SCHEDULER);
		} else {
			this->ecoMode->setBoolean(false);
			if (getThermostatModel() == MODEL_BAC_002_ALW){
				this->schedulesMode->setString(SCHEDULES_MODE_OFF);
				this->holdState->setString(HOLD_STATE_MANUAL);
			}
		}
	}

    // The selected mode and observed activity need not agree while a relay
    // changes state. A single BAC wire cannot attest to the other outputs.
    void updateModeAndAction() {
        const bool on = deviceOn->getBoolean();
        const char* selected = MODE_OFF;
        const char* active = ACTION_HEATING;
        if (on) {
            if (getThermostatModel() == MODEL_BHT_002_GBLW) {
                selected = schedulesMode->equalsString(SCHEDULES_MODE_AUTO) ? MODE_AUTO : MODE_HEAT;
            } else if (systemMode->equalsString(SYSTEM_MODE_HEAT)) {
                selected = MODE_HEAT;
            } else if (systemMode->equalsString(SYSTEM_MODE_COOL)) {
                selected = MODE_COOL;
                active = ACTION_COOLING;
            } else if (systemMode->equalsString(SYSTEM_MODE_FAN)) {
                selected = MODE_FAN;
                active = ACTION_FAN;
            } else {
                selected = active = nullptr;
            }
        }
        // A status update must never send a command back to the controller.
        mode->setSuppressOnChange();
        mode->setString(selected);
        const char* wire = isSupportingHeatingRelay() ? ACTION_HEATING :
                           isSupportingCoolingRelay() ? ACTION_COOLING : nullptr;
        if (state->isNull()) active = on ? nullptr : ACTION_OFF;
        else if (state->equalsString(STATE_OFF)) {
            if (!on) active = ACTION_OFF;
            else active = wire && wire != active ? nullptr : ACTION_IDLE;
        } else if (wire) active = wire;
        action->setString(active);
    }

	void updatePreset() {
		if (this->ecoMode->getBoolean()){
			this->preset->setString(PRESET_AWAY);
		} else if (getThermostatModel() == MODEL_BAC_002_ALW && this->schedulesMode->equalsString(SCHEDULES_MODE_AUTO)){
			this->preset->setString(PRESET_SCHEDULER);
		} else {
			this->preset->setString(PRESET_NONE);
		}
	}

    void lockedToMcu(WProperty* property) {
       	if (!this->receivingDataFromMcu) {
       		//55 AA 00 06 00 05 06 01 00 01 01
       		byte dt = (this->locked->getBoolean() ? 0x01 : 0x00);
       		unsigned char deviceOnCommand[] = { 0x55, 0xAA, 0x00, 0x06, 0x00, 0x05,
       		                                    0x06, 0x01, 0x00, 0x01, dt};
       		commandCharsToSerial(11, deviceOnCommand);
       		//notifyState();
       	}
    }

    bool receivedSchedules() {
        return !writes.schedulePending() && (network->isDebug() || schedulesDataPoint != 0);
    }

    void notifyState() {
        lastStateNotify = 0;
    }

    void notifySchedules() {
    	lastScheduleNotify = 0;
    }

    void resetAll() {
        receiveIndex = -1;
        commandLength = -1;
        recoveredHeader = false;
    }



    int saveSettings(bool resume) {
        const byte bits = becaBits1->getByte();
        const bool previous = !(bits & BECABITS1_SWITCHBACKOFF);
        int error = 0;
        if (previous != resume) {
            auto* settings = network->getSettings();
            if (!settings->beginUpdate()) error = 503;
            else {
                // This path is entered only on a change. Toggle the one persisted bit.
                becaBits1->setByte(static_cast<byte>(bits ^ BECABITS1_SWITCHBACKOFF));
                if (!settings->endUpdate()) error = 500;
            }
        }
        // MQTT updates the property before its callback. Report the durable value on failure.
        switchBackToAuto->setSuppressOnChange();
        switchBackToAuto->setBoolean(error ? previous : resume);
        return error;
    }

	bool hasDevicesWithHassAutodiscoverSupport(byte device){
		for (unsigned int i=0; i<sizeof(devicesWithHassAutodiscoverSupport); i++){
			if (devicesWithHassAutodiscoverSupport[i]==device) return true;
		}
		return false;
	}

	bool hasDevicesWithHassAutodiscoverSupport(){
		return hasDevicesWithHassAutodiscoverSupport(getThermostatModel());
	}

	bool hasInfoPage() override {
		return true;
	}

	void printInfoPage(WCheckedPrint* page) override {
#ifdef BECA_PANEL_CAPTURE
        auto number = [page](const __FlashStringHelper* title, uint64_t value) {
            htmlTableRowTitle(page, title);
            page->print(static_cast<unsigned long long>(value));
            htmlTableRowEnd(page);
        };
        number(F("UART boot ID:"), captureBootId);
        number(F("UART RX overruns:"), captureOverruns);
        number(F("UART RX errors:"), captureErrors);
        number(F("UART RX count:"), captureRx.count);
        htmlTableRowTitle(page, F("UART RX bytes:"));
        captureRx.render(page);
        htmlTableRowEnd(page);
        number(F("UART TX count:"), captureTx.count);
        htmlTableRowTitle(page, F("UART TX bytes:"));
        captureTx.render(page);
        htmlTableRowEnd(page);
#endif

        auto age = [page](const __FlashStringHelper* label, unsigned long at) {
            htmlTableRowTitle(page, label);
            if (at) {
                page->print((wMillis() - at) / 1000);
                page->print(F(" seconds ago"));
            } else page->print(F("None yet"));
            htmlTableRowEnd(page);
        };
        auto row = [page](const __FlashStringHelper* label, const char* value) {
            htmlTableRowTitle(page, label);
            page->print(value && *value ? value : "Unknown");
            htmlTableRowEnd(page);
        };
        auto reading = [page](const __FlashStringHelper* label, auto* property) {
            htmlTableRowTitle(page, label);
            if (property && !property->isNull()) {
                page->print(property->getDouble(), 1);
                page->print(F(" &deg;C"));
            } else page->print(F("Unknown"));
            htmlTableRowEnd(page);
        };

        row(F("MCU-Initialized:"), isMcuInitialized() ? "Yes" : "No");
        row(F("MCU-ID:"), htmlEscapedString(mcuId->c_str()).c_str());
        age(F("Last MCU report:"), lastMcuReceived);
        age(F("Last heartbeat sent:"), lastHeartBeat);
        age(F("Last Time Request:"), lastTimeRequested);
        age(F("Last Time Sent:"), lastTimeSent);
        if (!controllerReady() || writes.pending()) {
            row(F("Controller state:"), writes.pending() ? "Awaiting confirmation" : "Waiting for reports");
            return;
        }

        row(F("Device On:"), deviceOn->getBoolean() ? "On" : "Off");
        reading(F("Current Temperature:"), actualTemperature);
        if (actualFloorTemperature) reading(F("Current Floor-Temperature:"), actualFloorTemperature);
        if (getThermostatModel() == MODEL_BHT_002_GBLW) {
            auto raw = [page](const __FlashStringHelper* label, int32_t value) {
                htmlTableRowTitle(page, label);
                page->print(value);
                htmlTableRowEnd(page);
            };
            if (actualTemperature->isNull()) raw(F("Sensor raw (0x03):"), panel.temperature);
            if (panel.floor != INT32_MIN) raw(F("Floor raw (0x66):"), panel.floor);
            if (panel.sensor >= 0) raw(F("Sensor code (0x67):"), panel.sensor);
            if (panel.floorFlag >= 0) raw(F("Floor flag (0x68):"), panel.floorFlag);
        }
        reading(F("Target Temperature:"), targetTemperature);
        row(F("Current Mode:"), mode->c_str());
        row(F("Schedules Mode:"), schedulesMode->c_str());
        row(F("Eco Mode:"), ecoMode->getBoolean() ? "On" : "Off");
        row(F("Hold State:"), holdState->c_str());
        if (getThermostatModel() == MODEL_BAC_002_ALW) {
            row(F("BAC-System Mode:"), systemMode->c_str());
            row(F("Fan Mode:"), fanMode->c_str());
        }
        row(F("Current Action:"), action->c_str());
        const bool wired = isSupportingHeatingRelay() || isSupportingCoolingRelay();
        row(F("Activity source:"), wired ? "Relay input" : "Estimated from temperatures");
        if (wired) row(F("Current State:"), state->c_str());
    }
};


#endif
