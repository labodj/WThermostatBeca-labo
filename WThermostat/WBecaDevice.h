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

const static char HTTP_CONFIG_SCHTAB_HEAD[]         PROGMEM = R"=====(
	<input type="hidden" name="baseline" value="%s"><div class="schedules" data-day="%d" data-minute="%d" data-offset="%u">
)=====";
const static char HTTP_CONFIG_SCHTAB_TD[]         PROGMEM = R"=====(
	<label>Time<input type="time" name="%c%ch" value="%s" required></label>
	<label>Temperature (&deg;C)<input type="number" name="%c%ct" min="%u" max="%s" step="%s" value="%s" required></label>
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
"avty_mode":"all",
"avty":[{"topic":"~/tele/LWT","payload_available":"Online","payload_not_available":"Offline"},
        {"topic":"~/tele/mcu","payload_available":"Online","payload_not_available":"Offline"}],
"act_t":"~/stat/things/thermostat/properties",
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
"avty":[{"topic":"~/tele/LWT","payload_available":"Online","payload_not_available":"Offline"},
        {"topic":"~/tele/mcu","payload_available":"Online","payload_not_available":"Offline"}],
)=====";
static const char DISCOVERY_WIFI_AVAILABLE[] PROGMEM = R"=====("avty_t":"~/tele/LWT","pl_avail":"Online","pl_not_avail":"Offline",
)=====";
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

#define COUNT_DEVICE_MODELS 2
#define MODEL_BHT_002_GBLW 0
#define MODEL_BAC_002_ALW 1
#define HEARTBEAT_INTERVAL 10000
#define MINIMUM_INTERVAL 2000
#define STATE_COMPLETE 6
#define PIN_STATE_HEATING_RELAY 5
#define PIN_STATE_COOLING_RELAY 4
#define ECOMODETEMP 20.0
#define ECOMODETEMP_COOL 26.0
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
const char* PROP_SUPPORTHEATINGRELAY PROGMEM = "supportingHeatingRelay";
const char* PROP_SUPPORTCOOLINGRELAY PROGMEM = "supportingCoolingRelay";
const char* PROP_DEADZONETEMP PROGMEM = "deadzoneTemp";
const char* PROP_BECARES1 PROGMEM = "becares1";
const char* PROP_BECARES2 PROGMEM = "becares2";
const char* PROP_BECARES3 PROGMEM = "becares3";
const char* PROP_BECARES4 PROGMEM = "becares4";
const char* PROP_BECARES5 PROGMEM = "becares5";
const char* PROP_BECARES6 PROGMEM = "becares6";
const char* PROP_BECARES7 PROGMEM = "becares7";
const char* PROP_BECARES8 PROGMEM = "becares8";
const char* PROP_SWITCHBACKTOAUTO PROGMEM = "switchBackToAuto";
const char* TITL_SWITCHBACKTOAUTO PROGMEM = "switch Back from Manual to Auto at next Schedule";
const char* PROP_FLOORSENSOR PROGMEM = "floorSensor";
const char* PROP_PRECISION PROGMEM = "precision";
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
		network->log()->trace(F("Beca start (%d)"), ESP.getMaxFreeBlockSize());
		startMcuInitialize();
		/* properties */

		if (network->getSettingsOld()){
			if (network->getSettingsOld()->getNetworkSettingsVersion()==NETWORKSETTINGS_PRE_FAS114){
				network->log()->notice(F("Reading BecaDeviceSettings PRE_FAS114"));
				network->getSettingsOld()->setByte(PROP_BECABITS1, 0x00);
				network->getSettingsOld()->setByte(PROP_BECABITS2, 0x00);
				network->getSettingsOld()->setByte(PROP_THERMOSTATMODEL, MODEL_BHT_002_GBLW);
				network->getSettingsOld()->setByte(PROP_SCHEDULESDAYOFFSET, 0);
			} else if (network->getSettingsOld()->getApplicationSettingsVersion()==network->getSettingsOld()->getApplicationSettingsCurrent()-1){
				network->log()->notice(F("Reading BecaDeviceSettings FLAG_OPTIONS_APPLICATION -1"));
				network->getSettingsOld()->setByte(PROP_BECABITS1, 0x00);
				network->getSettingsOld()->setByte(PROP_BECABITS2, 0x00);
				network->getSettingsOld()->setByte(PROP_THERMOSTATMODEL, MODEL_BHT_002_GBLW);
				network->getSettingsOld()->setByte(PROP_SCHEDULESDAYOFFSET, 0);
			}
		}

		network->log()->trace(F("Beca settings (%d)"), ESP.getMaxFreeBlockSize());
		// read beca bits 
		this->becaBits1 = network->getSettings()->setByte(PROP_BECABITS1,
			(network->getSettingsOld() && network->getSettingsOld()->existsSetting(PROP_BECABITS1) ? network->getSettingsOld()->getByte(PROP_BECABITS1) : 0x00));
		this->becaBits2 = network->getSettings()->setByte(PROP_BECABITS2,
			(network->getSettingsOld() && network->getSettingsOld()->existsSetting(PROP_BECABITS2) ? network->getSettingsOld()->getByte(PROP_BECABITS2) : 0x00));
		// Split mqtt setting into bits - so we keep settings storage compatibility
		if (this->becaBits1->getByte() == 0xFF) this->becaBits1->setByte(BECABITS1_RELAY_HEAT); // compatibility

		// Heating Relay and State property
		this->supportingHeatingRelay = new WProperty(PROP_SUPPORTHEATINGRELAY, nullptr, BOOLEAN);
		this->supportingHeatingRelay->setBoolean(this->becaBits1->getByte() & BECABITS1_RELAY_HEAT);
		this->supportingCoolingRelay = new WProperty(PROP_SUPPORTCOOLINGRELAY, nullptr, BOOLEAN);
		this->supportingCoolingRelay->setBoolean(this->becaBits1->getByte() & BECABITS1_RELAY_COOL);

		if (this->supportingHeatingRelay->getBoolean() && this->supportingCoolingRelay->getBoolean()) {
			this->supportingCoolingRelay->setBoolean(false);
		}

		this->deadzoneTemp = network->getSettings()->setByte(PROP_DEADZONETEMP, 1);
		this->deadzoneTemp->setByte(constrain(this->deadzoneTemp->getByte(), 1, 5));


		// some reserved Bytes
		network->getSettings()->setByte(PROP_BECARES1, 255);
		network->getSettings()->setByte(PROP_BECARES2, 255);
		network->getSettings()->setByte(PROP_BECARES3, 255);
		network->getSettings()->setByte(PROP_BECARES4, 255);
		network->getSettings()->setByte(PROP_BECARES5, 255);
		network->getSettings()->setByte(PROP_BECARES6, 255);
		network->getSettings()->setByte(PROP_BECARES7, 255);
		network->getSettings()->setByte(PROP_BECARES8, 255);
		

		network->log()->trace(F("Beca settings switchBackToAuto (%d)"), ESP.getMaxFreeBlockSize());
		// switch back property
		this->switchBackToAuto = new WProperty(PROP_SWITCHBACKTOAUTO, TITL_SWITCHBACKTOAUTO, BOOLEAN);
		this->switchBackToAuto->setBoolean(!(this->becaBits1->getByte() & BECABITS1_SWITCHBACKOFF));
		this->switchBackToAuto->setVisibility(ALL);
		this->switchBackToAuto->setReadOnly(false);
		this->switchBackToAuto->setMqttSendChangedValues(true);
		this->switchBackToAuto->setOnChange([this](WProperty* p) { saveSettings(p->getBoolean()); });
		this->addProperty(switchBackToAuto);
		network->log()->trace(F("Beca settings switchBackToAuto done (%d)"), ESP.getMaxFreeBlockSize());

		// Floor Sensor 
		this->floorSensor = new WProperty(PROP_FLOORSENSOR, nullptr, BOOLEAN);
		this->floorSensor->setBoolean(this->becaBits1->getByte() & BECABITS1_FLOORSENSOR);

		// precicion (must be initialized before Temperature Values)
		this->temperaturePrecision = new WProperty(PROP_PRECISION, nullptr, DOUBLE);
		this->temperaturePrecision->setDouble(temperatureStepFromBits(this->becaBits1->getByte()));
		this->temperaturePrecision->setReadOnly(true);


    	this->actualTemperature = new WTemperatureProperty(PROP_ACTUALTEMPERATURE, TITL_ACTUALTEMPERATURE);
    	this->actualTemperature->setReadOnly(true);
		this->actualTemperature->setOnChange(std::bind(&WBecaDevice::onChangeActualTemperature, this, std::placeholders::_1));
		this->actualTemperature->setMqttSendChangedValues(true);
    	this->addProperty(actualTemperature);
		network->log()->trace(F("Beca settings actualTemperature done (%d)"), ESP.getMaxFreeBlockSize());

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
		network->log()->trace(F("Beca settings targetTemperature done (%d)"), ESP.getMaxFreeBlockSize());


    	this->deviceOn = new WOnOffProperty(PROP_DEVICEON, TITL_DEVICEON);
    	this->deviceOn->setOnChange(std::bind(&WBecaDevice::deviceOnToMcu, this, std::placeholders::_1));
		this->deviceOn->setMqttSendChangedValues(true);
    	this->addProperty(deviceOn);
		network->log()->trace(F("Beca settings deviceOn done (%d)"), ESP.getMaxFreeBlockSize());
		
		this->schedulesMode = new WProperty(PROP_SCHEDULESMODE, TITL_SCHEDULESMODE, STRING, 4);
		this->schedulesMode->setAtType(ATTYPE_SCHEDULESMODE);
		this->schedulesMode->addEnumString(SCHEDULES_MODE_OFF);
		this->schedulesMode->addEnumString(SCHEDULES_MODE_AUTO);
		this->schedulesMode->setOnChange(std::bind(&WBecaDevice::schedulesModeToMcu, this, std::placeholders::_1));
		this->schedulesMode->setMqttSendChangedValues(true);
		this->addProperty(schedulesMode);
		network->log()->trace(F("Beca settings schedulesMode done (%d)"), ESP.getMaxFreeBlockSize());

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
		network->log()->trace(F("Beca settings holdState done (%d)"), ESP.getMaxFreeBlockSize());

    	this->ecoMode = new WOnOffProperty(PROP_ECOMODE, TITL_ECOMODE);
    	this->ecoMode->setOnChange(std::bind(&WBecaDevice::ecoModeToMcu, this, std::placeholders::_1));
    	this->ecoMode->setVisibility(ALL);
		this->ecoMode->setMqttSendChangedValues(true);
    	this->addProperty(ecoMode);
		network->log()->trace(F("Beca settings ecoMode done (%d)"), ESP.getMaxFreeBlockSize());

    	this->locked = new WOnOffProperty(PROP_LOCK, TITL_LOCK);
    	this->locked->setOnChange(std::bind(&WBecaDevice::lockedToMcu, this, std::placeholders::_1));
    	this->locked->setVisibility(ALL);
		this->locked->setMqttSendChangedValues(true);
    	this->addProperty(locked);
		network->log()->trace(F("Beca settings locked done (%d)"), ESP.getMaxFreeBlockSize());


		network->log()->trace(F("Beca settings model (%d)"), ESP.getMaxFreeBlockSize());
    	//Model
    	this->actualFloorTemperature = nullptr;

    	if (getThermostatModel() == MODEL_BHT_002_GBLW) {
			if (this->floorSensor->getBoolean()){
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
        	this->fanMode->addEnumString(FAN_MODE_NONE);
        	this->fanMode->addEnumString(FAN_MODE_LOW);
        	this->fanMode->addEnumString(FAN_MODE_MEDIUM);
			this->fanMode->addEnumString(FAN_MODE_HIGH);
			this->fanMode->addEnumString(FAN_MODE_AUTO);
			this->fanMode->setOnChange(std::bind(&WBecaDevice::fanModeToMcu, this, std::placeholders::_1));
			this->fanMode->setMqttSendChangedValues(true);
        	this->addProperty(fanMode);
    	}
		network->log()->trace(F("Beca settings model done (%d)"), ESP.getMaxFreeBlockSize());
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


		if (getThermostatModel() == MODEL_BHT_002_GBLW) {
			//disable Cooling Relay if enabled on heating-thermostat
			this->supportingCoolingRelay->setBoolean(false);
		}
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

		network->log()->trace(F("Beca settings page schedule (%d)"), ESP.getMaxFreeBlockSize());
		// Pages
		WPage * schedulePage=new WPage(ID_PAGE_SCHEDULE, TITLE_PAGE_SCHEDULE);
		schedulePage->setPrintPage([this,schedulePage](AsyncWebServerRequest* request, WCheckedPrint* page) {
			if (!receivedSchedules()) { page->print(F("Schedules are not available yet; waiting for the controller.")); return; }
			this->network->log()->notice(PSTR("Schedules"));
			page->format(HTTP_CONFIG_PAGE_BEGIN, ((String)getId()+"_"+schedulePage->getId()).c_str(), this->network->getCsrfToken());
			const bool timed = this->wClock->isValidTime();
            char baseline[2 * (sizeof schedules + 3) + 1];
            scheduleBaseline(baseline);
            page->format(HTTP_CONFIG_SCHTAB_HEAD, baseline,
                timed ? (this->wClock->getWeekDay() + getSchedulesDayOffset()) % 7 : -1,
                timed ? this->wClock->getHours() * 60 + this->wClock->getMinutes() : -1, static_cast<unsigned>(getSchedulesDayOffset()));
            char step[6], maximum[6];
            dtostrf(1.0 / getTemperatureFactor(), 0, 1, step);
            dtostrf(getTemperatureFactor() > 255.0 / 35.0 ? 255.0 / getTemperatureFactor() : 35.0, 0, 1, maximum);
            const unsigned minimum = getThermostatModel() == MODEL_BAC_002_ALW ? 10U : 5U;
            const char weekdays[] = "SunMonTueWedThuFriSat";
            auto weekday = [&](unsigned day) { return weekdays + 3 * ((day + 7 - getSchedulesDayOffset() % 7) % 7); };
            for (const char* day = SCHEDULES_DAYS; *day; ++day) {
                if (day == SCHEDULES_DAYS) page->format(PSTR("<fieldset><legend>%.3s–%.3s</legend>"), weekday(1), weekday(5));
                else page->format(PSTR("<fieldset><legend>%.3s</legend>"), weekday(day == SCHEDULES_DAYS + 1 ? 6 : 0));
                for (const char* period = SCHEDULES_PERIODS; *period; ++period) {
					page->format("<fieldset class='schedule-period'><legend>Period %c</legend>", *period);
					char keyH[4];
					char keyT[4];
					snprintf(keyH, 4, "%c%ch", *day, *period);
					snprintf(keyT, 4, "%c%ct", *day, *period);
					//this->network->log()->verbose(PSTR("Period %s / %s"), keyH, keyT);
					page->format(HTTP_CONFIG_SCHTAB_TD,
					*day, *period, this->getSchedulesValue(keyH).c_str(),
						*day, *period, minimum, maximum, step, this->getSchedulesValue(keyT).c_str());
					page->print(F("</fieldset>"));
				}
				page->print(F("</fieldset>"));
			}
			page->format(HTTP_CONFIG_SCHTAB_FOOT, VERSION);
			page->format(HTTP_CONFIG_SAVE_BUTTON);
			page->format(HTTP_HOME_BUTTON);

		});
		schedulePage->setSubmittedPage([this,schedulePage](AsyncWebServerRequest* request, WCheckedPrint* page) {
			if (!receivedSchedules()) { page->print(F("Schedules are not available yet; no changes saved.")); return; }
			this->network->log()->notice(PSTR("submitted"));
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
			for (char *period=const_cast<char*>(SCHEDULES_PERIODS); *period > 0; period++){
				for (char *day=const_cast<char*>(SCHEDULES_DAYS); *day > 0; day++){
					char keyH[4];
					char keyT[4];
					snprintf(keyH, 4, "%c%ch", *day, *period);
					snprintf(keyT, 4, "%c%ct", *day, *period);
					String valueH = getValueOrEmpty(request, keyH);
					String valueT = getValueOrEmpty(request, keyT);
                    valid &= processSchedulesKeyValue(keyH, valueH.c_str());
                    valid &= processSchedulesKeyValue(keyT, valueT.c_str());
				}
			}
            if (!valid || !validSchedulesOrder()) {
                memcpy(schedules, previous, sizeof(schedules));
                schedulesChanged = false;
                page->print(F("Invalid schedules; no changes saved"));
                return;
            }
			if (schedulesChanged) {
				this->network->log()->notice(PSTR("Some schedules changed. Write to MCU..."));
				this->schedulesToMcu();
				page->print(F("Schedule sent to the thermostat."));
			} else {
				page->print(F("Nothing has been changed"));
			}
		});
		this->addPage(schedulePage);
		network->log()->trace(F("Beca settings page schedule done (%d)"), ESP.getMaxFreeBlockSize());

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
		

		lastHeartBeat = lastNotify = lastScheduleNotify  = lastLongLoop = lastTimeRequested = lastTimeSent = 0;
		timeIsRequested = timeIsRequestedLocaltime = timeIsRequestedSendZeroSecs = false;
		resetAll();
		for (int i = 0; i < STATE_COMPLETE; i++) {
			receivedStates[i] = false;
		}
		this->schedulesDataPoint = 0x00;

		network->log()->trace(F("Beca all done (%d)"), ESP.getMaxFreeBlockSize());
	}

    virtual void printConfigPage(AsyncWebServerRequest *request, WCheckedPrint* page) override {
    	network->log()->notice(PSTR("Beca thermostat config page"));
        page->format(HTTP_CONFIG_PAGE_BEGIN, getId(), this->network->getCsrfToken());

    	//ComboBox with model selection
        page->format(HTTP_COMBOBOX_BEGIN, PSTR("Thermostat model:"), "tm");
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
		page->format(HTTP_COMBOBOX_ITEM, "c", (rsMode == 2 ? HTTP_SELECTED : ""), PSTR("Cooling-Relay at GPIO 4"));
		page->format(HTTP_COMBOBOX_END);

		// Calculated Heating 
		page->format(HTTP_TEXT_FIELD_INTEGER, PSTR("Relay State Calculation: Deadzone/Deadband-Temperature (set here the same value as configured at Thermostat-Setup)"), "dz", 1, deadzoneTemp->getByte());

		// FloorSensor 
		page->format(HTTP_CHECKBOX_OPTION, PSTR("Floor Sensor enabled"),
		"fs", "fs", (this->floorSensor->getBoolean() ? HTTP_CHECKED : ""), "", PSTR("Enabled"));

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
		network->log()->notice(PSTR("Beca thermostat config page DONE"));
		return;
    }

    void saveConfigPage(AsyncWebServerRequest *request) override {
        const String model = getValueOrEmpty(request, "tm"), offset = getValueOrEmpty(request, "ws");
        if ((model != "0" && model != "1") || offset.length() != 1 || offset[0] < '0' || offset[0] > '6') {
            network->log()->warning(F("Invalid thermostat configuration ignored"));
            request->send(400, "text/plain", "Invalid thermostat model or day offset");
            return;
        }
        const String precision = getValueOrEmpty(request, "tp"), relay = getValueOrEmpty(request, "rs"), deadzone = getValueOrEmpty(request, "dz");
        if ((precision != "05" && precision != "10" && precision != "01") ||
            (relay != "_" && relay != "h" && relay != "c") ||
            deadzone.length() != 1 || deadzone[0] < '1' || deadzone[0] > '5') {
            request->send(400, "text/plain", "Invalid thermostat configuration");
            return;
        }
        network->log()->notice(PSTR("Save Beca config page"));
        this->thermostatModel->setByte(getValueOrEmpty(request, "tm").toInt());
        this->schedulesDayOffset->setByte(getValueOrEmpty(request, "ws").toInt());
		byte bb1 = becaBits1->getByte() & BECABITS1_SWITCHBACKOFF;
		byte bb2 = 0;
		if (getValueOrEmpty(request, "rs") == "h"){
			bb1 |= BECABITS1_RELAY_HEAT;
		} else if (getValueOrEmpty(request, "rs") == "c"){
			bb1 |= BECABITS1_RELAY_COOL;
		} else {
			// default no relaus
		}
		if (getValueOrEmpty(request, "tp") == "10"){
			bb1 |= BECABITS1_TEMP_10;
		} else if (getValueOrEmpty(request, "tp") == "01"){
			bb1 |= BECABITS1_TEMP_01;
		} else {
			// default 0.5
		}
		bb1 |= ((getValueOrEmpty(request, "fs") == HTTP_TRUE) ? BECABITS1_FLOORSENSOR : 0U);
		this->becaBits1->setByte(bb1);
		this->becaBits2->setByte(bb2); // meets r2d2

		this->deadzoneTemp->setByte(constrain(getValueOrEmpty(request, "dz").toInt(), 1, 5));
    }

    void loop(unsigned long now) override {
    	if (state != nullptr) {
    		bool heating = false;
    		bool cooling = false;
    		if ((isSupportingHeatingRelay()) && (state != nullptr)) {
    			heating = digitalRead(PIN_STATE_HEATING_RELAY);
				this->state->setString(heating ? STATE_HEATING : STATE_OFF);
    		} else if ((isSupportingCoolingRelay()) && (state != nullptr)) {
    			cooling = digitalRead(PIN_STATE_COOLING_RELAY);
				this->state->setString(cooling ? STATE_COOLING : STATE_OFF);
    		}
    	}
        serviceSerial(now);
        if (mcuInitialized && now - lastMcuReceived > 60000UL) startMcuInitialize();

		// to tasks only every second
		if (now - lastLongLoop >= 1000){
			updateCurrentSchedulePeriod();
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

    	//Heartbeat
    	//long now = millis();
    	if ((HEARTBEAT_INTERVAL > 0)
    			&& ((lastHeartBeat == 0)
    					|| (now - lastHeartBeat > HEARTBEAT_INTERVAL))) {
    		unsigned char heartBeatCommand[] =
    				{ 0x55, 0xAA, 0x00, 0x00, 0x00, 0x00 };
			network->log()->trace(F("sending heartBeatCommand"));
			network->logHeap(PSTR("HeartBeat"));
    		commandCharsToSerial(6, heartBeatCommand);
    		//commandHexStrToSerial("55 aa 00 00 00 00");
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
#ifdef BECA_PANEL_CAPTURE
        // The UART core clears these sticky flags on read. Count detection episodes.
        if (Serial.hasOverrun()) ++captureOverruns;
        if (Serial.hasRxError()) ++captureErrors;
#endif
        if (receiveIndex >= 0 && now - lastSerialByte > 1000UL) resetAll();
        while (Serial.available() > 0) {
            const int value = Serial.read();
            if (value < 0) break;
            const auto inChar = static_cast<unsigned char>(value);
#ifdef BECA_PANEL_CAPTURE
            captureRx.append(inChar);
#endif
            lastSerialByte = now;
            if (receiveIndex < -1 || receiveIndex >= static_cast<int>(sizeof(receivedCommand)) - 1) resetAll();
            receivedCommand[++receiveIndex] = inChar;
            if (receiveIndex < 2 && COMMAND_START[receiveIndex] != inChar) {
                resetAll();
                if (inChar == COMMAND_START[0]) receivedCommand[++receiveIndex] = inChar;
            } else if (receiveIndex == 5) {
                commandLength = receivedCommand[4] * 256 + receivedCommand[5];
                if (commandLength > static_cast<int>(sizeof(receivedCommand)) - 7) resetAll();
            } else if (commandLength >= 0 && receiveIndex == 6 + commandLength) {
                byte checksum = 0;
                for (int i = 0; i < receiveIndex; ++i) checksum += receivedCommand[i];
                if (checksum == inChar) {
                    lastMcuReceived = now;
                    processSerialCommand(now);
                }
                resetAll();
            }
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
#ifdef BECA_PANEL_CAPTURE
        const size_t sent = Serial.write(command, length);
        const size_t checksumSent = Serial.write(checksum);
        for (size_t i = 0; i < sent; ++i) captureTx.append(command[i]);
        if (checksumSent) captureTx.append(checksum);
#else
        Serial.write(command, length);
        Serial.write(checksum);
#endif
        if (network->log()->isEnabled(LOG_LEVEL_TRACE))
            network->log()->trace(F("commandCharsToSerial: %s, ChckSum 0x%02x"),
                getCommandAsString(length, command).c_str(), checksum);
    }

    bool publishMcuAvailability(bool force) {
        const bool online = isDeviceStateComplete();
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
		network->logHeap("sending networkMode to MCU");
		network->log()->trace(F("sending networkMode to Mcu: %d"), state);
		unsigned char mcuCommand[] = { 0x55, 0xaa, 0x00, 0x03, 0x00, 0x01,
				static_cast<unsigned char>(state) };
		commandCharsToSerial(7, mcuCommand);
		//  unsigned char configCommand[] = { 0x55, 0xAA, 0x00, 0x03, 0x00,
		//		0x01, 0x00 };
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
        const byte dayOffset = getSchedulesDayOffset();
        TIME_T time;
        wClock->BreakTime(epoch + dayOffset * SECS_PER_DAY, time);
        const byte year = time.year % 100;
        const byte weekday = time.day_of_week == 1 ? 7 : time.day_of_week - 1;
        byte divider = 1;
        if (localtime) divider = SECONDS_DIVIDER;
        // Some MCUs round early seconds up to 30. Send zero until the scheduled sync at :30.
        const byte seconds = timeIsRequestedSendZeroSecs ? 0 : time.second / divider;

        network->log()->trace(F("sendActual%sTimeToBeca %lu + %d days: %02d.%02d.%02d %02d:%02d:%02d (/%d=%d) (dow: %d)"),
            localtime ? "Local" : "GMT", epoch, dayOffset, year, time.month, time.day_of_month,
            time.hour, time.minute, time.second, divider, seconds, weekday);
        unsigned char command[] = {0x55, 0xaa, 0x00, static_cast<byte>(localtime ? 0x1c : 0x0c),
            0x00, 0x08, 0x01, year, time.month, time.day_of_month, time.hour, time.minute, seconds, weekday};
        commandCharsToSerial(sizeof(command), command);
        lastTimeSent = millis();
    }

    void printHomeControls(WCheckedPrint* page) override {
        page->print(F("<section class='dashboard'><div class='fresh'><span role='status'></span><a href='/config'>Refresh</a></div>"));
        if (!controllerReady()) {
            page->print(F("<p>Waiting for the thermostat controller.</p></section>"));
            return;
        }
        const double temperature = actualTemperature->getDouble();
        const unsigned minimum = getThermostatModel() == MODEL_BAC_002_ALW ? 10U : 5U;
        const unsigned arc = temperature > minimum ? (temperature < 35 ?
            static_cast<unsigned>((temperature - minimum) * 270 / (35 - minimum)) : 270U) : 0U;
        const char* activity = action->c_str();
        page->format(PSTR("<form method='post' action='/save_control'><input type='hidden' name='csrf' value='%s'>"),
                     network->getCsrfToken());
        page->format(PSTR("<section class='climate' aria-label='Temperature'><div class='dial' style='--arc:%udeg'><div class='reading'><span>Current temperature</span><strong>"), arc);
        page->print(temperature, 1);
        // The controller can report a floor reading as its control temperature.
        page->format(PSTR("<small>&deg;C</small></strong><span class='activity' data-state='%s'>%s</span>"),
                     activity ? activity : "", activity ? activity : "Unknown");
        const bool editable = !targetTemperature->isReadOnly();
        unsigned minute = 0;
        byte days = 0;
        const int next = nextResumePeriod(days, minute);
        char when[24] = {}, fragment[5] = {};
        if (next >= 0) {
            char prefix[13] = {};
            if (days == 1) strcpy(prefix, "tomorrow ");
            if (days > 1) snprintf(prefix, sizeof prefix, "in %u days ", static_cast<unsigned>(days));
            snprintf(when, sizeof when, "%s%02u:%02u", prefix, minute / 60, minute % 60);
            snprintf(fragment, sizeof fragment, "#%c%ch", SCHEDULES_DAYS[next / 18], SCHEDULES_PERIODS[(next % 18) / 3]);
        }
        if (editable) {
            page->print(F("<span class='confirmed'>Target "));
            page->print(targetTemperature->getDouble(), 1);
            page->print(F(" &deg;C</span>"));
        } else {
            page->print(F("<span class='confirmed'>Target managed by ECO</span>"));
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
                page->print(F("<small class='manual'>Setting a target switches the schedule to manual.</small>"));
        }
        page->print(F("</section><section class='settings' aria-label='Climate controls'>"));
        const bool heatingOnly = getThermostatModel() == MODEL_BHT_002_GBLW;
        for (auto property : {mode, preset, fanMode}) {
            if (!property) continue;
            const char* current = property->c_str();
            page->format(PSTR("<div class='choice'><label>%s<select name='%s'>"), heatingOnly ? (property == mode ? "Control" : "Eco") : property->getTitle(), property->getId());
            for (auto item = property->enumValues(); item; item = item->next) {
                const char* choice = item->c_str();
                const char* label = choice;
                if (heatingOnly && property == mode) {
                    if (!strcmp(choice, MODE_HEAT)) label = "Manual";
                    else if (!strcmp(choice, MODE_AUTO)) label = "Schedule";
                } else if (heatingOnly && property == preset) {
                    label = !strcmp(choice, PRESET_AWAY) ? "On" : "Off";
                }
                page->format(PSTR("<option value='%s' %s>%s</option>"), choice, current && strcmp(choice, current) == 0 ? HTTP_SELECTED : "", label);
            }
            page->print(F("</select></label>"));
            printApply(page, property);
            page->print(F("</div>"));
            if (property == (heatingOnly ? mode : preset)) {
                printHomeToggle(page, PROP_SWITCHBACKTOAUTO, PSTR("Resume schedule at next period"), switchBackToAuto->getBoolean());
                if (editable && deviceOn->getBoolean() && schedulesMode->equalsString(SCHEDULES_MODE_OFF))
                    printResumeHint(page, next, when);
            }
        }
        printHomeToggle(page, "locked", PSTR("Keypad lock"), locked->getBoolean());
        page->format(PSTR("</section></form><a class='program' href='/thermostat_schedules%s' data-when='%s'%s>Weekly schedule <span aria-hidden='true'>&rarr;</span></a></section>"), fragment, when, deviceOn->getBoolean() ? "" : " data-off");
    }

    static void printHomeToggle(WCheckedPrint* page, const char* id, const char* label, bool enabled) {
        page->format(PSTR("<input type='hidden' name='%s' value='%s'>"
                          "<button class='keypad' type='submit' name='apply' value='%s' formnovalidate"
                          " role='switch' aria-checked='%s'>%s <span aria-hidden='true'>%s</span></button>"),
                     id, enabled ? "false" : "true", id, enabled ? "true" : "false", label, enabled ? "On" : "Off");
    }

    void printResumeHint(WCheckedPrint* page, int period, const char* when) {
        page->print(F("<small class='resume-hint'>"));
        if (!switchBackToAuto->getBoolean()) page->print(F("Manual hold"));
        else if (period < 0) page->print(F("Return time unavailable."));
        else {
            page->format(PSTR("Back to schedule &middot; %s &middot; "), when);
            page->print(schedules[period + 2] / getTemperatureFactor(), 1);
            page->print(F(" &deg;C"));
        }
        page->print(F("</small>"));
    }

    static void printApply(WCheckedPrint* page, WProperty* property) {
        page->format(PSTR("<button type='submit' name='apply' value='%s'"), property->getId());
        if (property->getType() != DOUBLE) page->print(F(" formnovalidate"));
        page->print(property->getType() == DOUBLE ? F(">Set target</button>") : F(">Apply</button>"));
    }

    bool submitHomeControl(AsyncWebServerRequest* request) override {
        // The /save_ dispatcher has already checked POST, authentication and CSRF.
        if (!controllerReady()) { request->send(503); return true; }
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
                request->redirect(URI_CONFIG, 303);
                return true;
            }
            for (WProperty* property : {targetTemperature, mode, preset, fanMode, locked}) {
                if (!property || command->value() != property->getId()) continue;
                auto field = request->getParam(property->getId(), true);
                if (field && field->value().length() <= 16 &&
                    strlen(field->value().c_str()) == field->value().length() && property->parse(field->value())) {
                    request->redirect(URI_CONFIG, 303);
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

    void handleUnknownMqttCallback(const String& stat_topic, const String& partialTopic, const String& payload, unsigned int length) override {
		network->log()->notice(F("handleUnknownMqttCallback %s|%s|%s" ), stat_topic.c_str(), partialTopic.c_str(), payload.c_str());
		// {"log":"handleUnknownMqttCallback home/test/stat/things/thermostat/properties / schedules / "}
        if (partialTopic == SCHEDULES || partialTopic == "schedules/") {
            if (!receivedSchedules()) return;
            if (length) {
                network->log()->notice(PSTR("Payload for schedules -> set and send schedules..."));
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
                    network->log()->notice(PSTR("Some schedules changed. Write to MCU..."));
                    schedulesToMcu();
                } else {
                    network->log()->notice(PSTR("No schedules changed."));
                }
            } else {
                network->log()->notice(PSTR("Empty payload for schedules -> send schedules..."));
            }
            sendSchedulesToMqtt();
    	} else if (partialTopic.equals(MCUCOMMAND)) {
			//send to MCU
			network->log()->notice(PSTR("Received %s: %s"), MCUCOMMAND.c_str(), payload.c_str());
			commandHexStrToSerial(payload);
		} else if (partialTopic.equals("wifiap")) {
			network->log()->notice(PSTR("setDesiredModeAp"));
			network->setDesiredModeAp();
		} else if (partialTopic.equals("wififallback")) {
			network->log()->notice(PSTR("setDesiredModeAp"));
			network->setDesiredModeFallback();
		} else if (partialTopic.equals("wifistation") || partialTopic.equals("wfistation")) {
			network->log()->notice(PSTR("setDesiredModeStation"));
			network->setDesiredModeStation();
		}
    }

	bool sendSchedulesToMqtt(){
        if (!receivedSchedules()) return false;
		WStringStream* response = network->getMQTTResponseStream();
		WJson json(response);
        writeSchedulesJson(json);
		String stat_topic = network->getMqttTopic() + (String)"/" + String(MQTT_STAT) + (String)"/things/" + String(getId()) + (String)"/";
		return network->publishMqtt((stat_topic+SCHEDULES).c_str(), response);
	}


	int getSchedulesPeriod(const char* key) {
		if (strlen(key) == 3) {
			for (int i = 0; i < 6; i++) {
				if (SCHEDULES_PERIODS[i] == key[1]) {
					return i;
					break;
				}
			}
		}
		return -1;
	}

	int getSchedulesStartAddress(const char* key, byte period) {
		if (strlen(key) == 3) {
			if (key[0] == SCHEDULES_DAYS[0]) {
				return 0;
			} else if (key[0] == SCHEDULES_DAYS[1]) {
				return 18;
			} else if (key[0] == SCHEDULES_DAYS[2]) {
				return 36;
			}
		}
		return -1;
	}

	String getSchedulesValue(const char* key) {
		char buf[8];
		size_t size = sizeof buf;
		buf[0]=0;
		const int period = getSchedulesPeriod(key);
		if (period < 0) return String(buf);
		const int startAddr = getSchedulesStartAddress(key, period);
		if (startAddr < 0) return String(buf);
		if (key[2] == 'h') {
			snprintf(buf, size, "%02u:%02u", static_cast<unsigned>(schedules[startAddr + period * 3 + 1]), static_cast<unsigned>(schedules[startAddr + period * 3 + 0]));
		} else if (key[2] == 't') {
			//temperature
            const double temperature = schedules[startAddr + period * 3 + 2] / getTemperatureFactor();
            dtostrf(temperature, 0, 1, buf);
		}
		//network->log()->verbose(PSTR("getSch %s->%s"), key, buf);
		return String(buf);
	}
    // Exact contents and interpretation of the program shown by this form.
    void scheduleBaseline(char* out) {
        const byte profile[] = {static_cast<byte>(getThermostatModel()),
            static_cast<byte>(getTemperatureFactor()), getSchedulesDayOffset()};
        auto append = [&out](byte b) {
            static const char digits[] = "0123456789abcdef";
            *out++ = digits[b >> 4];
            *out++ = digits[b & 15];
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

    bool validSchedulesKeyValue(const char* key, const char* value) {
        if (!key || !value || getSchedulesPeriod(key) < 0 || getSchedulesStartAddress(key, 0) < 0) return false;
        if (key[2] == 'h') {
            const size_t length = strlen(value);
            const size_t colon = length == 4 ? 1 : 2;
            if ((length != 4 && length != 5) || value[colon] != ':') return false;
            for (size_t i = 0; i < length; ++i)
                if (i != colon && (value[i] < '0' || value[i] > '9')) return false;
            return atoi(value) < 24 && atoi(value + colon + 1) < 60;
        }
        if (key[2] != 't' || !*value) return false;
        char* end;
        const double temperature = strtod(value, &end);
        const double encoded = temperature * getTemperatureFactor();
        const double minimum = getThermostatModel() == MODEL_BAC_002_ALW ? 10.0 : 5.0;
        return end != value && !*end && std::isfinite(temperature) && temperature >= minimum && temperature <= 35 &&
            encoded <= 255 && fabs(encoded - round(encoded)) < 0.001;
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
        if (!validSchedulesKeyValue(key, value)) return false;
        const int period = getSchedulesPeriod(key);
        const int start = getSchedulesStartAddress(key, period) + period * 3;
        if (key[2] == 'h') {
            const char* colon = strchr(value, ':');
            const byte hour = atoi(value), minute = atoi(colon + 1);
            schedulesChanged |= schedules[start] != minute || schedules[start + 1] != hour;
            schedules[start] = minute;
            schedules[start + 1] = hour;
        } else {
            const byte temperature = static_cast<byte>(round(strtod(value, nullptr) * getTemperatureFactor()));
            schedulesChanged |= schedules[start + 2] != temperature;
            schedules[start + 2] = temperature;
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
			network->log()->notice(F("fanModeToMcu"));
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
			network->log()->notice(F("systemModeToMcu"));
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


	void startMcuInitialize(){
        // Partial edits must use a schedule received from this MCU session.
        schedulesDataPoint = 0;
        currentSchedulePeriod = -1;
        lastScheduleNotify = 0;
        for (bool& ready : receivedStates) ready = false;
        lastMcuAttempt = 0;
        mcuRetryCount = 0;
		network->log()->warning(F("startMcuInitialize"));
		this->mcuInitialized=false;
		this->mcuInitializeState=1;
	}

	void mcuInitialize(){
        const unsigned long now = millis();
        if (mcuInitializeState == 2 || mcuInitializeState == 6) {
            const unsigned long timeout = mcuRetryCount >= 3 ? 30000UL : 3000UL;
            if (now - lastMcuAttempt < timeout) return;
            if (++mcuRetryCount > 3) mcuRetryCount = 0;
            mcuInitializeState = mcuInitializeState == 2 ? 1 : 5;
        }
		if (!this->receivingDataFromMcu) {
            lastMcuAttempt = now;
			switch (mcuInitializeState){
			case 1:
				network->log()->notice(F("Query Product Information"));
				//send to device 
				//Query Product Information:   55 aa 00 01 00 00
				{
					unsigned char mcuCommand[] = { 0x55, 0xAA, 0x00, 0x01, 0x00, 0x00 };
					commandCharsToSerial(6, mcuCommand);
				}
				mcuInitializeState++;
				break;
			case 2:
				/* wait for answer of 1 */
				break;
			case 3:
				network->log()->notice(F("Query the MCU working mode."));
				//send to device 
				//Query Product Information:   55 aa 00 02 00 00
				{
					unsigned char mcuCommand[] = { 0x55, 0xAA, 0x00, 0x02, 0x00, 0x00 };
					commandCharsToSerial(6, mcuCommand);
				}
				mcuInitializeState++;
				mcuInitializeState=5; // FIXME HY08WE: no answer from MCU on Working Mode Query 
				break;
			case 4:
				/* wait for answer of 3 */
				break;
			case 5:
				network->log()->notice(F("Query all DPs."));
				//send to device 
				//Query Product Information:   55 aa 00 08 00 00
				queryAllDPs();
				mcuInitializeState++;
				break;
			case 6:
				/* wait for answer of 5 */
				break;

			case 7:
				/* all done */
				mcuInitialized=true;
				this->mcuInitializeState=0;
				network->log()->notice(F("mcuInitialized"));
				updateTargetTemperature();
				updateModeAndAction();
				break;
			default:
                // Idle and unsupported states send no initialization commands.
                break;
			}
		}

	}

    bool isDeviceStateComplete() override {
        return network->isDebug() || controllerReady();
    }

    bool controllerReady() {
        return mcuInitialized && millis() - lastMcuReceived <= 60000UL && receivedRequiredReports();
    }

    bool receivedRequiredReports() {
        for (unsigned i = 0; i < STATE_COMPLETE; ++i)
            if (!receivedStates[i]) return false;
        return getThermostatModel() != MODEL_BAC_002_ALW ||
            (receivedStates[STATE_COMPLETE] && receivedStates[STATE_COMPLETE + 1]);
    }

    byte getSchedulesDayOffset() {
    	return schedulesDayOffset->getByte();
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
		// https://www.home-assistant.io/docs/mqtt/discovery/
        WStringStream buffer(SIZE_JSON_PACKET - 128);
        auto publishConfig = [&](const char* component, const String& id) {
            String topic;
            if (!id.length() || buffer.overflowed() || !topic.concat(F("homeassistant/")) ||
                !topic.concat(component) || !topic.concat("/") || !topic.concat(id) ||
                !topic.concat(F("/config"))) return false;
            return network->publishMqtt(topic.c_str(), &buffer, true);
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
                dtostrf(temperaturePrecision->getDouble(), 3, 1, precision);
                if (!writeDiscoveryTemplate(buffer, DISCOVERY_CLIMATE,
                        {id.c_str(), firmware.c_str(), mac.c_str(), network->getIdx(), name.c_str(),
                         firmware.c_str(), ip.c_str(), network->getMqttTopic()}) ||
                    !writeDiscoveryTemplate(buffer, heating ? DISCOVERY_HEAT : DISCOVERY_FAN_COIL, {precision, precision})) return false;
            }
        }
        sent = publishConfig("climate", id) && sent;

        struct Entity { const char* component; const char* suffix; const char* name; PGM_P availability; PGM_P format; const char* switchProperty = nullptr; };
        const Entity entities[] = {
            {"sensor", "_sensor", "Temperature", DISCOVERY_MCU_AVAILABLE, DISCOVERY_SENSOR},
            {"sensor", "_floorsensor", "Temperature Floor", DISCOVERY_MCU_AVAILABLE,
                heating && floorSensor->getBoolean() ? DISCOVERY_SENSORFLOOR : nullptr},
            {"sensor", "_rssi", "WiFi RSSI", DISCOVERY_WIFI_AVAILABLE, DISCOVERY_SENSORRSSI},
            {"sensor", "_ip", "IP", DISCOVERY_WIFI_AVAILABLE, DISCOVERY_SENSORIP},
            {"switch", "_keypad_lock", "Keypad lock", DISCOVERY_MCU_AVAILABLE, PSTR("\"icon\":\"mdi:lock\","), "locked"},
            {"switch", "_resume_schedule", "Resume schedule at next period", DISCOVERY_MCU_AVAILABLE,
                PSTR("\"entity_category\":\"config\","), PROP_SWITCHBACKTOAUTO}
        };
        for (const auto& entity : entities) {
            buffer.flush();
            id = discoveryId(entity.suffix);
            if (!removeDiscovery && entity.format) {
                if (!writeDiscoveryTemplate(buffer, DISCOVERY_ENTITY,
                        {entity.name, id.c_str(), firmware.c_str(), mac.c_str(), network->getMqttTopic()}) ||
                    !writeDiscoveryTemplate(buffer, entity.availability, {}) ||
                    !writeDiscoveryTemplate(buffer, entity.format, {})) return false;
                if (entity.switchProperty && !writeDiscoveryTemplate(buffer, DISCOVERY_SWITCH,
                        {entity.switchProperty, entity.switchProperty})) return false;
            }
            sent = publishConfig(entity.component, id) && sent;
        }
		return sent;
	}

protected:

    byte getThermostatModel() {
        return activeThermostatModel;
    }

    bool isSupportingHeatingRelay() {
        return this->supportingHeatingRelay->getBoolean();
    }

    bool isSupportingCoolingRelay() {
        return this->supportingCoolingRelay->getBoolean();
    }

	static double temperatureStepFromBits(byte flags) {
        if (flags & BECABITS1_TEMP_01) return 0.1;
        if (flags & BECABITS1_TEMP_10) return 1.0;
        return 0.5;
    }

    double getTemperaturePrecision() {
		return this->temperaturePrecision->getDouble();
	}
	double getTemperatureFactor() {
		return 1 / this->temperaturePrecision->getDouble();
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
    double targetTemperatureManualMode;
    WProperty* deviceOn;
    WProperty* state;
    WProperty* targetTemperature;
    WProperty* actualTemperature;
    WProperty* actualFloorTemperature;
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
	WProperty *becaBits2;
    byte schedules[54]{};
    bool receivedStates[STATE_COMPLETE + 2]{}; // Common reports, then BAC system mode and fan speed.
    byte schedulesDataPoint;
    byte activeThermostatModel;
    WProperty* thermostatModel;
    WProperty *supportingHeatingRelay;
	WProperty *supportingCoolingRelay;
	WProperty *deadzoneTemp;
	WProperty *temperaturePrecision;
	WProperty *switchBackToAuto;
	WProperty *floorSensor;
    WProperty* ntpServer;
    WProperty* schedulesDayOffset;
	WProperty *mcuId;
    THandlerFunction onConfigurationRequest;
	THandlerFunction onPowerButtonOn;
    unsigned long lastNotify, lastScheduleNotify, lastLongLoop;
    bool schedulesChanged;
	int currentSchedulePeriod;
	bool timeIsRequested, timeIsRequestedLocaltime, timeIsRequestedSendZeroSecs;

    bool mcuInitialized;
    int mcuInitializeState;
    unsigned long lastSerialByte = 0;
    unsigned long lastMcuReceived = 0;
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

        case 0x03:
            if (type == Value && length == 4) {
                //actual Temperature
                //e.g. 23C: 55 aa 01 07 00 08 03 02 00 04 00 00 00 2e
                newValue = decodeMcuValue(value) / getTemperatureFactor();
                changed = !actualTemperature->equalsDouble(newValue);
                actualTemperature->setDouble(newValue);
                receivedStates[5] = true;
                logPoint("actualTemperature_x03", (changed ? LOG_LEVEL_TRACE : LOG_LEVEL_VERBOSE));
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
                    network->log()->trace("Manual Mode changed to %s", (newB ? "on" : "off"));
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
                this->schedulesDataPoint = id;
                const bool scheduleChanged = memcmp(schedules, value, sizeof(schedules)) != 0;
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
                // Distinct from the raw BAC schedule. Keep the advisory flag visible in the log.
                logPoint("boolean_x68", LOG_LEVEL_VERBOSE);
                return true;
            }
            break;
        case 0x66:
            if (type == Value && length == 4) {
                //MODEL_BHT_002_GBLW - actualFloorTemperature
                //55 aa 01 07 00 08 66 02 00 04 00 00 00 00
                newValue = decodeMcuValue(value) / getTemperatureFactor();
                if (actualFloorTemperature != nullptr) {
                    changed = !actualFloorTemperature->equalsDouble(newValue);
                    actualFloorTemperature->setDouble(newValue);
                }
                logPoint("actualFloorTemperature_x66", (changed ? LOG_LEVEL_TRACE : LOG_LEVEL_VERBOSE));
                return true;
            } else if (type == Enum && length == 1) {
                //MODEL_BAC_002_ALW - systemMode
                //cooling:     55 AA 00 06 00 05 66 04 00 01 00
                //heating:     55 AA 00 06 00 05 66 04 00 01 01
                //ventilation: 55 AA 00 06 00 05 66 04 00 01 02
                if (systemMode != nullptr && value[0] <= 2) {
                    receivedStates[STATE_COMPLETE] = true;
                    changed = value[0] != getSystemModeAsByte();
                    switch (value[0]) {
                    case 0x00 :
                        systemMode->setString(SYSTEM_MODE_COOL);
                        break;
                    case 0x01 :
                        systemMode->setString(SYSTEM_MODE_HEAT);
                        break;
                    case 0x02 :
                        systemMode->setString(SYSTEM_MODE_FAN);
                        break;
                    default:
                        // Unsupported MCU modes retain the last accepted value.
                        break;
                    }
                }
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
                if (fanMode != nullptr && value[0] <= 3) {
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

    void processSerialCommand(unsigned long now) {
        if (commandLength < 0 || commandLength > static_cast<int>(sizeof(receivedCommand)) - 7) return;
        if (receivedCommand[3] == 0 && commandLength != 1) return;
    	if (commandLength > -1) {
			bool knownCommand = false;
    		//unknown
    		//55 aa 00 00 00 00
    		this->receivingDataFromMcu = true;
			// header 
			if (receivedCommand[0] == 0x55 && receivedCommand[1] == 0xaa) {
				//version
				if (receivedCommand[2] == 0x00 || receivedCommand[2] == 0x01 || receivedCommand[2] == 0x03 ){
					if (receivedCommand[3] == 0x00) {
						switch (receivedCommand[6]) {
						case 0x00:
						case 0x01:
							knownCommand = true;
							//ignore, heartbeat MCU
							//55 aa 01 00 00 01 01
							//55 aa 01 00 00 01 00
							if (receivedCommand[6] == 0x00){
                                startMcuInitialize();
								network->log()->notice(F("MCU sent first heart beat") );
							}
							break;
						default:
                            // Keep unrecognized heartbeat values on the unknown-command path.
                            break;
						}
					} else if (receivedCommand[3] == 0x02) {
						//ignore, MCU response to working mode
						//55 aa 01 02 00 00
						network->log()->trace(F("MCU working mode %d %d"), receivedCommand[4] , receivedCommand[5] );
						if (mcuInitializeState==4) mcuInitializeState++;
						knownCommand = true;
					} else if (receivedCommand[3] == 0x03) {
						//ignore, MCU response to wifi state
						//55 aa 01 03 00 00
						network->log()->trace(F("MCU wifi state response"));
						knownCommand = true;
					} else if ((receivedCommand[3] == 0x04 && commandLength == 0) ||
                               (receivedCommand[3] == 0x05 && commandLength == 1 && receivedCommand[6] <= 1)) {
                        // Both physical pairing gestures start local recovery. Echo the command in its empty ACK.
                        knownCommand = true;
                        if (onConfigurationRequest) {
                            unsigned char ack[] = {0x55, 0xAA, 0x00, receivedCommand[3], 0x00, 0x00};
                            commandCharsToSerial(sizeof(ack), ack);
                            onConfigurationRequest();
                        }
                    } else if (receivedCommand[3] == 0x07) {
                        const byte* const end = receivedCommand + 6 + commandLength;
                        const byte* first = receivedCommand + 6;
                        // Check the whole frame before any property or callback can change state.
                        for (const byte* dp = first; dp < end;) {
                            if (end - dp < 4) break;
                            const unsigned length = dp[2] * 256U + dp[3];
                            if (length > static_cast<unsigned>(end - dp - 4)) break;
                            dp += 4 + length;
                            if (dp == end) knownCommand = true;
                        }
                        if (knownCommand) {
                            bool stateChanged = false;
                            for (const byte* dp = first; dp < end;) {
                                const unsigned length = dp[2] * 256U + dp[3];
                                bool changed = false;
                                if (!applyDataPoint(dp[0], dp[1], dp + 4, length, changed))
                                    knownCommand = false;
                                stateChanged |= changed;
                                dp += 4 + length;
                            }
                            if (mcuInitializeState == 6 && receivedRequiredReports()) mcuInitializeState = 7;
                            if (stateChanged) notifyState();
                            if (knownCommand && first[2] * 256 + first[3] + 4 != commandLength)
                                logIncomingCommand("combined status", LOG_LEVEL_TRACE);
                        }
                    } else if (receivedCommand[3] == 0x01) {
						// Product ID Answer
						// 55 aa 01 01 00 15
						// HE AD VR CM LENGT 
						network->log()->notice(F("Product ID Answer from MCU (commandLength: %d)"), commandLength);
						logIncomingCommand("productId" , LOG_LEVEL_NOTICE);
						knownCommand=true;
						if (commandLength>=5){
							unsigned int len = static_cast<unsigned>(commandLength);
                            char buf[33];
                            if (len > sizeof(buf) - 1) len = sizeof(buf) - 1;
							for (unsigned int i=0;i<len;i++){
								buf[i]=static_cast<char>(receivedCommand[6+i]);
							}
							buf[len]=0;
							this->mcuId->setString(buf); 
							if (mcuInitializeState==2) mcuInitializeState++;
							network->log()->notice(F("Product ID: '%s'"), buf);

						}
					} else if (receivedCommand[3] == 0x0C) {
						//Request for time sync from MCU : 55 aa 01 0c 00 00
						network->log()->notice(F("Request for GMT time sync from MCU"));
						this->sendActualTimeToBecaRequested(false);
						lastTimeRequested=now;
						knownCommand=true;
					} else if (receivedCommand[3] == 0x1C) {
						//Request for time sync from MCU : 55 aa 01 1c 00 00
						network->log()->notice(F("Request for local time sync from MCU"));
						this->sendActualTimeToBecaRequested(true);
						lastTimeRequested=now;
						knownCommand=true;
					}

				} //55 aa 00|01
			} // 55 aa
			this->receivingDataFromMcu = false;
			if (!knownCommand){
				logIncomingCommand("unknown", LOG_LEVEL_WARNING);
			}
    	} // command length

		
    }

    void deviceOnToMcu(WProperty* property) {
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
	/* gets called:
	 * If MCU sends changed manualTemperature
	 * If MCU sends mode Change
	 * If Scheduler Period Changed
	 */
    void updateTargetTemperature() {
		targetTemperature->setReadOnly(ecoMode->getBoolean());
		if (ecoMode->getBoolean()) {
			targetTemperature->setSuppressOnChange();
			if (getThermostatModel() == MODEL_BAC_002_ALW &&
			 (this->systemMode->equalsString(SYSTEM_MODE_COOL) || this->systemMode->equalsString(SYSTEM_MODE_FAN))){
				targetTemperature->setDouble(ECOMODETEMP_COOL);
			} else {
				targetTemperature->setDouble(ECOMODETEMP);
			}
			updateRelaySimulation();
		} else if ((this->currentSchedulePeriod != -1) && (schedulesMode->equalsString(SCHEDULES_MODE_AUTO))) {
			double temp = (double) schedules[this->currentSchedulePeriod + 2] / getTemperatureFactor();
            if (network->log()->isEnabled(LOG_LEVEL_NOTICE)) {
                network->log()->notice(F("We take temperature from period '%c%c', Schedule temperature is %s"),
                    SCHEDULES_DAYS[currentSchedulePeriod / 18], SCHEDULES_PERIODS[(currentSchedulePeriod % 18) / 3],
                    String(temp).c_str());
            }
			targetTemperature->setSuppressOnChange();
			targetTemperature->setDouble(temp);
			updateRelaySimulation();
		} else {
			targetTemperature->setSuppressOnChange();
			targetTemperature->setDouble(targetTemperatureManualMode);
			updateRelaySimulation();
		}
	}

    // Day 0 is Sunday after applying the configured day offset. A terminal
    // midnight belongs to the end of the day. Equal starts select the last entry.
    int schedulePeriodAt(byte day, unsigned minute, unsigned* nextStart = nullptr) const {
        const int group = day == 0 ? 36 : (day == 6 ? 18 : 0);
        const byte previous = (day + 6) % 7;
        int active = (previous == 0 ? 36 : (previous == 6 ? 18 : 0)) + 15;
        if (nextStart) *nextStart = 1440;
        for (int i = group; i < group + 18; i += 3) {
            const unsigned start = 60U * schedules[i + 1] + schedules[i];
            if (i == group + 15 && start == 0 && (schedules[i - 3] || schedules[i - 2])) break;
            if (start > minute) {
                if (nextStart) *nextStart = start;
                break;
            }
            active = i;
        }
        return active;
    }

    int nextResumePeriod(byte& days, unsigned& minute) {
        if (!receivedSchedules() || !wClock->isValidTime() || currentSchedulePeriod < 0) return -1;
        byte day = (wClock->getWeekDay() + getSchedulesDayOffset()) % 7;
        minute = 60U * wClock->getHours() + wClock->getMinutes();
        const int current = schedulePeriodAt(day, minute);
        for (days = 0; days <= 7; ++days) {
            unsigned next;
            const int period = schedulePeriodAt(day, minute, &next);
            if (period != current) return period;
            if (next < 1440) {
                minute = next;
                const int following = schedulePeriodAt(day, minute);
                if (following != current) return following;
                // All six starts coincide and resolve to the same carried period.
            }
            day = (day + 1) % 7;
            minute = 0;
        }
        return -1;
    }

    void updateCurrentSchedulePeriod() {
        if (receivedSchedules() && wClock->isValidTime()) {
            const byte day = (wClock->getWeekDay() + getSchedulesDayOffset()) % 7;
            const int newPeriod = schedulePeriodAt(day, 60U * wClock->getHours() + wClock->getMinutes());
			if (/*(getThermostatModel() != MODEL_ET_81_W) && */ (this->switchBackToAuto->getBoolean()) &&
				(this->currentSchedulePeriod > -1) && (newPeriod != this->currentSchedulePeriod) &&
				(this->schedulesMode->equalsString(SCHEDULES_MODE_OFF))) {
				network->log()->notice(PSTR("Changed automatically back to Schedule from Manual"));
				this->schedulesMode->setString(SCHEDULES_MODE_AUTO);
			}
			if (this->currentSchedulePeriod!=newPeriod){
				this->currentSchedulePeriod = newPeriod;
				network->log()->notice(PSTR("SchedulePeriod Changed"));
				updateTargetTemperature();
			}
    	} else {
			this->currentSchedulePeriod = -1;
    	}
    }

    void onChangeTargetTemperature(WProperty* property) {
		if (ecoMode->getBoolean()) { updateTargetTemperature(); return; }
		network->log()->trace(PSTR("Got new targetTemperature"));
		bool force=false;
		if (schedulesMode->equalsString(SCHEDULES_MODE_AUTO)){
			network->log()->trace(PSTR("Got new targetTemperature: Switching from Schdule to Manual"));
			// The mode callback refreshes the target, so retain the requested value first.
			targetTemperatureManualMode = this->targetTemperature->getDouble();
			schedulesMode->setString(SCHEDULES_MODE_OFF);
			force=true;
		}
		if (schedulesMode->equalsString(SCHEDULES_MODE_OFF)){
			// only set targetTemperatureManualMode and targetTemperatureManualModeToMcu() if current mode is Manual
			if (force || !WProperty::isEqual(targetTemperatureManualMode, this->targetTemperature->getDouble(), 0.01)) {
				if (!force) targetTemperatureManualMode = this->targetTemperature->getDouble();
				if (network->log()->isEnabled(LOG_LEVEL_TRACE))
                    network->log()->trace(F("onChangeTargetTemperature, temp: %s"), String(targetTemperatureManualMode).c_str());
				targetTemperatureManualModeToMcu();
				schedulesMode->setString(SCHEDULES_MODE_OFF);
			} else if (network->log()->isEnabled(LOG_LEVEL_TRACE)) {
                network->log()->trace(F("setTargetTemperatureNoChange, temp: %s"), String(this->targetTemperature->getDouble()).c_str());
			}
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
        if (!this->deviceOn->getBoolean()) {
            if (!isSupportingHeatingRelay() && !isSupportingCoolingRelay()) this->state->setString(STATE_OFF);
            updateModeAndAction();
            return;
        }
		double actual=actualTemperature->getDouble();
		double target=targetTemperature->getDouble();
		int dz=deadzoneTemp->getByte();
		bool isHeating=false;
		bool isCooling=false;
        if (getThermostatModel() == MODEL_BHT_002_GBLW){
            isHeating=true;
        } else if (getThermostatModel() == MODEL_BAC_002_ALW){
            if (!systemMode) return;
            if (this->systemMode->equalsString(SYSTEM_MODE_HEAT)){
                isHeating=true;
            } else if (this->systemMode->equalsString(SYSTEM_MODE_COOL) || this->systemMode->equalsString(SYSTEM_MODE_FAN)){
                isCooling=true;
            }
        }
		if (!isSupportingHeatingRelay() && isHeating){
			if (actual>=target){
				network->log()->notice(F("RelaySimulation: State OFF"));
				this->state->setString(STATE_OFF);
			} else if (actual <= (target - dz)){
				this->state->setString(STATE_HEATING);
				network->log()->notice(F("RelaySimulation: State HEATING"));
			} else {
				network->log()->notice(F("RelaySimulation: NOOP"));
			}
		}
		if (!isSupportingCoolingRelay() && isCooling){
			if (actual<=target){
				network->log()->notice(F("RelaySimulation: State OFF"));
				this->state->setString(STATE_OFF);
			} else if (actual >= (target + dz) || this->state->equalsString(STATE_COOLING) || this->state->equalsString(STATE_FAN)){
		
				if (this->systemMode->equalsString(SYSTEM_MODE_FAN)){
					this->state->setString(STATE_FAN);
					network->log()->notice(F("RelaySimulation: State FAN"));
				} else {
					this->state->setString(STATE_COOLING);
					network->log()->notice(F("RelaySimulation: State COOLING"));
				}
			}
		}
        updateModeAndAction();
	}

    void schedulesModeToMcu(WProperty* property) {
    	if (!this->receivingDataFromMcu) {
			network->log()->trace(F("schedulesModeToMcu %s"), property->c_str());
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

	void holdStateRequest(WProperty* property) {
		if (holdState->equalsString(HOLD_STATE_ECO)){
		} else if (schedulesMode->equalsString(SCHEDULES_MODE_OFF)){
			this->holdState->setString(HOLD_STATE_MANUAL);
		} else {
			this->holdState->setString(HOLD_STATE_SCHEDULER);
		}	
	}

	void holdFromScheduler(){
		if (ecoMode->getBoolean()){
			//if ecoMode is On we must not return an holdState
			holdState->setString(HOLD_STATE_ECO);
		} else if (schedulesMode->equalsString(SCHEDULES_MODE_OFF)){
			holdState->setString(HOLD_STATE_MANUAL);
		} else {
			holdState->setString(HOLD_STATE_SCHEDULER);
		}
	}

    void ecoModeToMcu(WProperty* property) {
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
        // Power callbacks can refresh the derived mode before this command finishes.
        const String requestedMode(property->c_str());
		network->log()->trace(F("modeToMcu %s"), requestedMode.c_str());
		if (getThermostatModel() == MODEL_BHT_002_GBLW) {
			if (requestedMode == MODE_OFF){
				this->deviceOn->setBoolean(false);
				this->schedulesMode->setString(SCHEDULES_MODE_OFF);
			} else {
				this->deviceOn->setBoolean(true);
				if (requestedMode == MODE_AUTO){
					this->schedulesMode->setString(SCHEDULES_MODE_AUTO);
				} else if (requestedMode == MODE_HEAT){
					this->schedulesMode->setString(SCHEDULES_MODE_OFF);
				} else {
					network->log()->warning(F("modeToMcu unknown mode %s"), requestedMode.c_str());
				}
			}
		} else if (getThermostatModel() == MODEL_BAC_002_ALW){		
			if (requestedMode == MODE_OFF){
				this->deviceOn->setBoolean(false);
			} else {
				this->deviceOn->setBoolean(true);
				if (requestedMode == MODE_AUTO){
					// not really supported
					this->schedulesMode->setString(SCHEDULES_MODE_AUTO);
					this->holdState->setString(HOLD_STATE_SCHEDULER);
					this->fanMode->setString(FAN_MODE_AUTO);
					this->systemMode->setString(SYSTEM_MODE_COOL);
				} else if (requestedMode == MODE_HEAT){
					this->systemMode->setString(SYSTEM_MODE_HEAT);
				} else if (requestedMode == MODE_COOL){
					this->systemMode->setString(SYSTEM_MODE_COOL);
				} else if (requestedMode == MODE_FAN){
					this->systemMode->setString(SYSTEM_MODE_FAN);
				} else {
					network->log()->warning(F("modeToMcu unknown mode %s"), requestedMode.c_str());
				}
			}
		}
        updateRelaySimulation();
	}


	void presetToMcu(WProperty* property) {
		network->log()->trace(F("presetToMcu %s"), property->c_str());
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

    void updateModeAndAction() {
        // Derived status must not send mode commands back to the MCU.
        this->mode->setSuppressOnChange();
		if (!this->deviceOn->getBoolean()){
			this->mode->setString(MODE_OFF);
		} else {
			if (getThermostatModel() == MODEL_BHT_002_GBLW){
				if (this->schedulesMode->equalsString(SCHEDULES_MODE_AUTO)){
					this->mode->setString(MODE_AUTO);
				} else {
					this->mode->setString(MODE_HEAT);
				}
			} else if (getThermostatModel() == MODEL_BAC_002_ALW){
				if (this->systemMode->equalsString(SYSTEM_MODE_HEAT)){
					this->mode->setString(MODE_HEAT);
				} else if (this->systemMode->equalsString(SYSTEM_MODE_COOL)){
					this->mode->setString(MODE_COOL);
				} else if (this->systemMode->equalsString(SYSTEM_MODE_FAN)){
					this->mode->setString(MODE_FAN);
				} else {
					// BUG
				}
			}
		}

        this->mode->setSuppressOnChange(false);
		// mode to action
		if (this->mode->equalsString(MODE_OFF)) this->action->setString(ACTION_OFF);
		else if (getThermostatModel() == MODEL_BAC_002_ALW) {
			if (this->state->equalsString(STATE_OFF)){
				this->action->setString(ACTION_IDLE);
			} else if (this->systemMode->equalsString(SYSTEM_MODE_HEAT)){
				this->action->setString(ACTION_HEATING);
			} else if (this->systemMode->equalsString(SYSTEM_MODE_COOL)){
				this->action->setString(ACTION_COOLING);
			} else if (this->systemMode->equalsString(SYSTEM_MODE_FAN)){
				this->action->setString(ACTION_FAN);
			} 
		} else if (getThermostatModel() == MODEL_BHT_002_GBLW){
			if (this->state->equalsString(STATE_OFF)){
				this->action->setString(ACTION_IDLE);
			} else this->action->setString(ACTION_HEATING);
		}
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
    	return ((network->isDebug()) || (this->schedulesDataPoint != 0x00));
    }

    void notifyState() {
    	lastNotify = 0;
    }

    void notifySchedules() {
    	lastScheduleNotify = 0;
    }

    void resetAll() {
       	receiveIndex = -1;
       	commandLength = -1;
    }



    int saveSettings(bool resume) {
        const byte bits = becaBits1->getByte();
        const bool previous = !(bits & BECABITS1_SWITCHBACKOFF);
        int error = 0;
        if (previous != resume) {
            auto* settings = network->getSettings();
            if (!settings->beginUpdate()) error = 503;
            else {
                becaBits1->setByte(resume ? bits & ~BECABITS1_SWITCHBACKOFF : bits | BECABITS1_SWITCHBACKOFF);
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

		htmlTableRowTitle(page, F("MCU-Initialized:"));
		page->print((this->isMcuInitialized() ? "Yes" : "No"));
		htmlTableRowEnd(page);

		htmlTableRowTitle(page, F("MCU-ID:"));
		char * mcuid=htmlEscape(this->mcuId->c_str());
		page->print(mcuid);
		free(mcuid);
		htmlTableRowEnd(page);

		htmlTableRowTitle(page, F("Device On:"));
		page->print((deviceOn->getBoolean() ? "Device On" : "Device Off"));
		htmlTableRowEnd(page);

		htmlTableRowTitle(page, F("Current Temperature:"));
		page->print(actualTemperature->getDouble());
		htmlTableRowEnd(page);

		if (getThermostatModel() == MODEL_BHT_002_GBLW && this->floorSensor->getBoolean()){
			htmlTableRowTitle(page, F("Current Floor-Temperature:"));
			page->print(actualFloorTemperature->getDouble());
			htmlTableRowEnd(page);
		}

		htmlTableRowTitle(page, F("Target Temperature:"));
		page->print(targetTemperature->getDouble());
		htmlTableRowEnd(page);

		htmlTableRowTitle(page, F("Current Mode:"));
		page->print(mode->c_str());
		htmlTableRowEnd(page);

		htmlTableRowTitle(page, F("Schedules Mode:"));
		page->print(schedulesMode->c_str());
		htmlTableRowEnd(page);

		htmlTableRowTitle(page, F("Eco Mode:"));
		page->print((ecoMode->getBoolean() ? "Eco On" : "Eco Off"));
		htmlTableRowEnd(page);

		htmlTableRowTitle(page, F("Hold State:"));
		page->print(holdState->c_str());
		htmlTableRowEnd(page);

		if (getThermostatModel() == MODEL_BAC_002_ALW){
			htmlTableRowTitle(page, F("BAC-System Mode:"));
			page->print(systemMode->c_str());
			htmlTableRowEnd(page);

			htmlTableRowTitle(page, F("Fan Mode:"));
			page->print(fanMode->c_str());
			htmlTableRowEnd(page);
		}

		htmlTableRowTitle(page, F("Current Action:"));
		page->print(action->c_str());
		htmlTableRowEnd(page);

		if ((isSupportingHeatingRelay()) || (isSupportingCoolingRelay())) {
			htmlTableRowTitle(page, F("Current State:"));
			page->print(state->c_str());
			htmlTableRowEnd(page);
		}


		htmlTableRowTitle(page, F("Last Heartbeat:"));
		if (lastHeartBeat>0){
			page->print((millis() - lastHeartBeat) / 1000);
			page->print(" seconds ago");
		} else {
			page->print("no pulse");
		}
		htmlTableRowEnd(page);

		htmlTableRowTitle(page, F("Last Time Request:"));
		if (lastTimeRequested>0){
			page->print((millis() - lastTimeRequested) / 1000);
			page->print(" seconds ago");
		} else {
			page->print("never requested");
		}
		htmlTableRowEnd(page);

		htmlTableRowTitle(page, F("Last Time Sent:"));
		if (lastTimeSent>0){
			page->print((millis() - lastTimeSent) / 1000);
			page->print(" seconds ago");
		} else {
			page->print("never requested");
		}
		htmlTableRowEnd(page);
	}
};


#endif
