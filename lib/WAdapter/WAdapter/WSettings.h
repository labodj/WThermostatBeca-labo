#ifndef W_SETTINGS_H
#define W_SETTINGS_H

#ifdef ARDUINO_ARCH_ESP8266
#include "WSettingsFlash.h"
inline WSettingsFlash settingsFlash((reinterpret_cast<uintptr_t>(&_settings_backup_start) - 0x40200000UL) / 4096);
#else
#include "EEPROM.h"
inline auto& settingsFlash = EEPROM;
#endif
#include <limits.h>
#include <new>
#include "WLog.h"
#include "WStringProperty.h"

// Numeric fields in existing ESP8266 images use little-endian storage.
static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "Settings require little-endian storage");

const byte STORED_FLAG_OLDLOW = 0x59; //1.00 ..
const byte STORED_FLAG_OLDHIGH = 0x63; //1.02
const byte STORED_FLAG_OLD = 0xF0; //FAS
const byte FLAG_OPTIONS_NETWORK_V1 = 0x64; //1.09
const byte FLAG_OPTIONS_NETWORK_V2 = 0x65; //PR2  (added static IP)
const byte FLAG_OPTIONS_NETWORK_V3 = 0x66; //1.23 (longer port)
const byte FLAG_OPTIONS_NETWORK_CURRENT = FLAG_OPTIONS_NETWORK_V3;
const int LEGACY_EEPROM_SIZE = 512;
const int EEPROM_SIZE = 1024;



class WSettingItem {
public:
	WProperty* value = nullptr;
	int address = 0;
	WSettingItem* next = nullptr;
};
const int NETWORKSETTINGS_UNKNOWN = 0;
const int NETWORKSETTINGS_PRE_102 = 1;
const int NETWORKSETTINGS_PRE_109 = 2;
const int NETWORKSETTINGS_PRE_FAS114 = 3;
const int NETWORKSETTINGS_PRE_FAS123 = 4;
const int NETWORKSETTINGS_PR2 = 5;
const int NETWORKSETTINGS_CURRENT = 6;


const int APPLICATIONSETTINGS_UNKNOWN = 0;

class WSettings {
public:
    bool writesEnabled = true;
	WSettings(const WSettings&) = delete;
	WSettings& operator=(const WSettings&) = delete;
	/// @brief 
	/// @param log 
	/// @param appSettingsFlag 
	/// @param compatMode
	WSettings(WLog* log, byte appSettingsFlag, bool compatMode) {
		this->log = log;
		this->appSettingsFlag = appSettingsFlag;
		this->reallyReadSettings = true;
		this->_settingsNetworkIsCurrent=false;
		this->_settingsApplicationIsCurrent=false;
		settingsFlash.begin(EEPROM_SIZE);
		writesEnabled = settingsFlash.length() == EEPROM_SIZE;
		const uint8_t epromStored = writesEnabled ? settingsFlash.read(0) : 0xFF;
		this->log->trace(F("settings: old byte 0: 0x%02x"), epromStored);
		this->_existsSettingsNetwork = false;
		this->_existsSettingsApplication = false;		
		this->_networkSettingsVersion=NETWORKSETTINGS_UNKNOWN;
		this->_applicationSettingsVersion=APPLICATIONSETTINGS_UNKNOWN;
		if ((epromStored>=FLAG_OPTIONS_NETWORK_V1) && (epromStored<=FLAG_OPTIONS_NETWORK_V3)){
			// klaus >=1.09 and fas >=1.14-fas
			this->log->trace(F("settings: NetworkSettings found"));
			this->_existsSettingsNetwork = true;
			switch (epromStored)
			{
			case FLAG_OPTIONS_NETWORK_V1:
				this->log->trace(F("V1"));
				this->_networkSettingsVersion=NETWORKSETTINGS_PRE_FAS123;
				break;
			case FLAG_OPTIONS_NETWORK_V2:
				this->log->trace(F("V2"));
				this->_networkSettingsVersion=NETWORKSETTINGS_PR2;
				break;
			case FLAG_OPTIONS_NETWORK_V3:
				this->log->trace(F("V3"));
				this->_networkSettingsVersion=NETWORKSETTINGS_CURRENT;
				this->_settingsNetworkIsCurrent=true;
				break;
			default:
                // The version-range guard above excludes other stored flags.
                break;
			}

			uint8_t epromStoredApplication = settingsFlash.read(1);
			this->log->trace(F("settings: old byte 1: 0x%02x"), epromStoredApplication);
			this->_applicationSettingsVersion=epromStoredApplication;
			if (epromStoredApplication == this->appSettingsFlag){
				this->log->trace(F("settings: App current"));
				this->_settingsApplicationIsCurrent=true;
				this->_existsSettingsApplication = true;
			}			
		} else if (compatMode){
			startAddressReadOffset=1;
			if (epromStored == STORED_FLAG_OLD){
				this->_existsSettingsNetwork = true;
				this->_existsSettingsApplication = true; // we support our old config
				this->_networkSettingsVersion=NETWORKSETTINGS_PRE_FAS114;
			} else if (epromStored >= STORED_FLAG_OLDLOW && epromStored <= STORED_FLAG_OLDHIGH){
				this->_existsSettingsNetwork = true;
				if (epromStored < 0x63) this->_networkSettingsVersion=NETWORKSETTINGS_PRE_102;
				else this->_networkSettingsVersion=NETWORKSETTINGS_PRE_109;
			}
		}

        _settingsNeedsUpdate = !_settingsNetworkIsCurrent || !_settingsApplicationIsCurrent;
		this->log->trace(F("WSettings done, networkSettingsVersion: 0x%02x, app: 0x%02x"), this->getNetworkSettingsVersion(), this->getApplicationSettingsVersion());
		settingsFlash.end();
	}

    ~WSettings() {
        if (updating) {
            closeStorage(false, false);
            delete[] snapshot;
        }
        while (firstSetting) {
            WSettingItem* item = firstSetting;
            firstSetting = item->next;
            delete item->value;
            delete item;
        }
    }

    bool save(WProperty* property) {
        if (updating) return true;
        if (!writesEnabled) return false;
        // Either layout can change offsets. Publish boot-time corrections only
        // with the complete migration, even when the network is already current.
        if (_settingsNeedsUpdate) return true;
        for (const WSettingItem* item = firstSetting; item; item = item->next) {
            if (item->value != property) continue;
            settingsFlash.begin(EEPROM_SIZE);
            const bool ready = settingsFlash.length() == EEPROM_SIZE;
            const bool staged = ready && save(item);
            const bool saved = staged && settingsFlash.commit();
            closeStorage(saved, !ready || staged);
            return saved;
        }
        return false;
    }

    bool save() {
        if (updating) return true;
        if (!writesEnabled) return false;
        settingsFlash.begin(EEPROM_SIZE);
        const bool ready = settingsFlash.length() == EEPROM_SIZE;
        const bool staged = ready && stageSettings();
        const bool saved = staged && settingsFlash.commit();
        closeStorage(saved, !ready || staged);
        if (saved) adoptSavedLayout();
        return saved;
    }

    // One form shares one EEPROM session, including extension records.
    bool beginUpdate(bool recover = false) {
        if (updating || (!writesEnabled && !recover)) return false;
        // One allocation, with no String copies or per-field heap blocks.
        // The layout is fixed until endUpdate() and is independent of the flash format.
        size_t bytes = 0;
        for (const WSettingItem* item = firstSetting; item; item = item->next)
            bytes += snapshotSize(item->value);
        snapshot = new (std::nothrow) char[bytes];
        if (!snapshot) return false;
        char* field = snapshot;
        for (const WSettingItem* item = firstSetting; item; item = item->next) {
            WProperty* property = item->value;
            // Snapshot the cached value without invoking any on-demand callbacks.
            const WPropertyValue value = property->getValue();
            field[0] = property->isNull();
            if (property->getType() == STRING)
                memcpy(field + 1, value.string, strlen(value.string) + 1);
            else if (!field[0])
                memcpy(field + 1, &value, sizeof(value));
            field += snapshotSize(property);
        }
        settingsFlash.begin(EEPROM_SIZE);
        if (settingsFlash.length() != EEPROM_SIZE) {
            settingsFlash.end(); delete[] snapshot; snapshot = nullptr; return false;
        }
        updating = true;
        return true;
    }

    bool endUpdate(bool valid = true) {
        if (!updating) return false;
        const bool staged = valid && stageSettings();
        const bool saved = staged && settingsFlash.commit();
        closeStorage(saved, staged);
        if (!saved) {
            const char* field = snapshot;
            for (WSettingItem* item = firstSetting; item; item = item->next) {
                WProperty* property = item->value;
                const bool wasNull = field[0];
                const char* data = field + 1;
                field += snapshotSize(property);
                if (wasNull) {
                    // setNull() retains a string's buffer. Restore it without a transient
                    // non-null notification. A null scalar may have no active typed value.
                    if (property->getType() == STRING)
                        memcpy(property->getValue().string, data, strlen(data) + 1);
                    property->setNull();
                    continue;
                }
                WPropertyValue value{};
                // Numeric values in this packed buffer need not be aligned.
                if (property->getType() != STRING) memcpy(&value, data, sizeof(value));
                switch (property->getType()) {
                    case BOOLEAN: property->setBoolean(value.asBoolean); break;
                    case BYTE: property->setByte(value.asByte); break;
                    case INTEGER: property->setInteger(value.asInteger); break;
                    case LONG: property->setLong(value.asLong); break;
                    case UNSIGNED_LONG: property->setUnsignedLong(value.asUnsignedLong); break;
                    case DOUBLE: property->setDouble(value.asDouble); break;
                    case STRING: property->setString(data); break;
                }
            }
        }
        if (saved) { adoptSavedLayout(); writesEnabled = true; }
        updating = false;
        delete[] snapshot; snapshot = nullptr;
        return saved;
    }

	bool existsSetting(const String& id) {
		return existsSetting(id.c_str());
	}

	bool existsSetting(const char* id) {
		return (getSetting(id) != nullptr);
	}

	bool existsSettingsNetwork() {
		return this->_existsSettingsNetwork;
	}
	bool existsSettingsApplication() {
		return this->_existsSettingsApplication;
	}

	bool settingsNeedsUpdate() {
		return this->_settingsNeedsUpdate;
	}

	unsigned int getNetworkSettingsVersion(){
		return this->_networkSettingsVersion;
	}
	unsigned int getApplicationSettingsVersion(){
		return this->_applicationSettingsVersion;
	}
	unsigned int getApplicationSettingsCurrent(){
		return this->appSettingsFlag;
	}
	bool getSettingsApplicationIsCurrent(){
		return this->_settingsApplicationIsCurrent;
	}
	bool getSettingsNetworkIsCurrent(){
		return this->_settingsNetworkIsCurrent;
	}

	int getCurrentSettingsAddress(){
		return (this->lastSetting != nullptr ?  this->lastSetting->address : 0);
	}
	int getLastSettingsAddress(){
		return (this->lastSetting != nullptr ?  this->lastSetting->address : 0);
	}

	WProperty* getSetting(const String& id) {
		return getSetting(id.c_str());
	}

	// Most callers already have a C string. A failed temporary String allocation
	// must never turn an existing key into a missing setting or a duplicate field.
	WProperty* getSetting(const char* id) {
		if (!id) return nullptr;
		WSettingItem* settingItem = firstSetting;
		while (settingItem != nullptr) {
			WProperty* setting = settingItem->value;
			if (strcmp(id, setting->getId()) == 0) {
				return setting;
			}
			settingItem = settingItem->next;
		}
		return nullptr;
	}

	bool exists(WProperty* property) {
		WSettingItem* settingItem = firstSetting;
		while (settingItem != nullptr) {
			if (settingItem->value == property) {
				return true;
			}
			settingItem = settingItem->next;
		}
		return false;
	}

	void add(WProperty* property) {
        // A transaction snapshots a fixed registration layout.
        if (updating) return;
		if (!exists(property)) {
			WSettingItem* settingItem = addSetting(property);
			//really load setting only from eeprom if not in updating mode
				if (this->reallyReadSettings) {

				log->trace(F("Loading setting: Address=%d, Id='%s', size=%d, Max: %d"),
					settingItem->address + startAddressReadOffset, property->getId(), property->getLength(), settingsEnd);
				if (settingItem->address + startAddressReadOffset + property->getLength() > settingsEnd){
					log->error(F("Settings read exceeds layout: %s"), property->getId());
					writesEnabled = false;
					return;
				}
				settingsFlash.begin(EEPROM_SIZE);
                if (settingsFlash.length() != EEPROM_SIZE) {
                    writesEnabled = false;
                    settingsFlash.end();
                    return;
                }
				switch (property->getType()) {
				case BOOLEAN:
					property->setBoolean(settingsFlash.read(settingItem->address + startAddressReadOffset) == 0xFF);
					break;
				case DOUBLE: {
					double d = 0;
					settingsFlash.get(settingItem->address + startAddressReadOffset, d);
					property->setDouble(d);
					break;
                }
				case INTEGER: {
                    int16_t value = 0;
                    settingsFlash.get(settingItem->address + startAddressReadOffset, value);
                    property->setInteger(value);
                    break;
                }
				case LONG: {
                    int32_t value = 0;
                    settingsFlash.get(settingItem->address + startAddressReadOffset, value);
                    property->setLong(value);
                    break;
                }
				case UNSIGNED_LONG: {
                    uint32_t value = 0;
                    settingsFlash.get(settingItem->address + startAddressReadOffset, value);
                    property->setUnsignedLong(value);
                    break;
                }
				case BYTE: {
                    byte by = settingsFlash.read(settingItem->address + startAddressReadOffset);
					property->setByte(by);
                    log->trace(F("Byte loaded: '0x%02x'"), by);
					break;
                }
				case STRING:
					readStringAt(WEepromAddress(settingItem->address + startAddressReadOffset), property);
					break;
				}
				settingsFlash.end();
			} else {
				log->trace(F("NOT reallyReading setting %s"), property->getId());
			}
            property->setSettingsNotification([this](auto* setting) {
                save(setting);
            });
		}
	}

	bool getBoolean(const char* id) {
		WProperty* setting = getSetting(id);
		return (setting != nullptr ? setting->getBoolean() : false);
	}

	WProperty* setBoolean(const char* id, bool value) {
		WProperty* setting = getSetting(id);
		if (setting == nullptr) {
            if (updating) return nullptr;
			setting = new WProperty(id, id, BOOLEAN);
			setting->setBoolean(value);
			add(setting);
		} else {
			setting->setBoolean(value);
		}
		return setting;
	}

	byte getByte(const char* id) {
		WProperty* setting = getSetting(id);
		return (setting != nullptr ? setting->getByte() : 0x00);
	}

	WProperty* setByte(const char* id, byte value) {
		WProperty* setting = getSetting(id);
		if (setting == nullptr) {
            if (updating) return nullptr;
			setting = new WProperty(id, id, BYTE);
			setting->setByte(value);
			add(setting);
		} else {
			setting->setByte(value);
		}
		return setting;
	}

	int getInteger(const char* id) {
		WProperty* setting = getSetting(id);
		return (setting != nullptr ? setting->getInteger() : 0);
	}

	WProperty* setInteger(const char* id, int value) {
		WProperty* setting = getSetting(id);
		if (setting == nullptr) {
            if (updating) return nullptr;
			setting = new WProperty(id, id, INTEGER);
			setting->setInteger(value);
			add(setting);
		} else {
			setting->setInteger(value);
		}
		return setting;
	}
	
	long getLong(const char* id) {
		WProperty* setting = getSetting(id);
		return (setting != nullptr ? setting->getLong() : 0);
	}

	WProperty* setLong(const char* id, long value) {
		WProperty* setting = getSetting(id);
		if (setting == nullptr) {
            if (updating) return nullptr;
			setting = new WProperty(id, id, LONG);
			setting->setLong(value);
			add(setting);
		} else {
			setting->setLong(value);
		}
		return setting;
	}

	unsigned long getUnsignedLong(const char* id) {
		WProperty* setting = getSetting(id);
		return (setting != nullptr ? setting->getUnsignedLong() : 0);
	}

	WProperty* setUnsignedLong(const char* id, unsigned long value) {
		WProperty* setting = getSetting(id);
		if (setting == nullptr) {
            if (updating) return nullptr;
			setting = new WProperty(id, id, UNSIGNED_LONG);
			setting->setUnsignedLong(value);
			add(setting);
		} else {
			setting->setUnsignedLong(value);
		}
		return setting;
	}

	double getDouble(const char* id) {
		WProperty* setting = getSetting(id);
		return (setting != nullptr ? setting->getDouble() : 0.0);
	}

	WProperty* setDouble(const char* id, double value) {
		WProperty* setting = getSetting(id);
		if (setting == nullptr) {
            if (updating) return nullptr;
			setting = new WProperty(id, id, DOUBLE);
			setting->setDouble(value);
			add(setting);
		} else {
			setting->setDouble(value);
		}
		return setting;
	}

	const char* getString(const char* id) {
		WProperty* setting = getSetting(id);
		return (setting != nullptr ? setting->c_str() : "");
	}


	WProperty* setString(const char* id, const char* value) {
		return setString(id, 32, value);
	}

	WProperty* setString(const char* id, byte length, const char* value) {
		WProperty* setting = getSetting(id);
		if (setting == nullptr) {
            if (updating) return nullptr;
			setting = new WStringProperty(id, id, length);
			setting->setString(value);
			add(setting);
		} else  {
			setting->setString(value);
		}
		return setting;
	}

	void copyValueFrom(const char* id, WSettings* settings2) {
		WProperty * oldProp;
		if (settings2 == nullptr) return;
		oldProp=settings2->getSetting(id);
		if (oldProp==nullptr) return;
		//WProperty* setting = getSetting(id);
	}

	bool reallyReadSettings;

	void setCurrentAddress(int address){
		// An invalid migration cursor must not wrap into the version bytes.
		currentAddress = address >= 0 && address <= settingsEnd ? address : settingsEnd;
	}
	int getCurrentAddress(){
		return this->currentAddress;
	}
protected:
	WSettingItem* addSetting(WProperty* setting) {
		WSettingItem* settingItem = new WSettingItem();
		settingItem->value = setting;
		if (this->lastSetting == nullptr) {
			settingItem->address = 0;
			this->firstSetting = settingItem;
			this->lastSetting = settingItem;
		} else {
			settingItem->address = this->getCurrentAddress();			
			this->lastSetting->next = settingItem;
			this->lastSetting = settingItem;
		}
		this->setCurrentAddress(settingItem->address + settingItem->value->getLength());
		return settingItem;
	}

	bool save(const WSettingItem* settingItem) {
		WProperty* setting = settingItem->value;

		log->trace(F("Saving setting: Address=%d, Id='%s', size=%d, Max: %d"),
			settingItem->address + startAddressSaveOffset, setting->getId(), setting->getLength(), settingsEnd);
		if (settingItem->address + startAddressSaveOffset + setting->getLength() > settingsEnd){
			log->error(F("Settings write exceeds layout: %s"), setting->getId());
			return false;
		}
		switch (setting->getType()){
		case BOOLEAN:
			//log->notice(F("Save boolean to EEPROM: id='%s'; value=%d"), setting->getId(), setting->getBoolean());
			settingsFlash.write(settingItem->address + startAddressSaveOffset, (setting->getBoolean() ? 0xFF : 0x00));
			break;
		case BYTE:
			settingsFlash.write(settingItem->address + startAddressSaveOffset, setting->getByte());
			break;
        case INTEGER: {
            const int value = setting->getInteger();
            if (value < INT16_MIN || value > INT16_MAX) return false;
            settingsFlash.put(settingItem->address + startAddressSaveOffset, static_cast<int16_t>(value));
            break;
        }
        case LONG: {
            const long value = setting->getLong();
#if LONG_MAX > INT32_MAX
            if (value < INT32_MIN || value > INT32_MAX) return false;
#endif
            settingsFlash.put(settingItem->address + startAddressSaveOffset, static_cast<int32_t>(value));
            break;
        }
        case UNSIGNED_LONG: {
            const unsigned long value = setting->getUnsignedLong();
#if ULONG_MAX > UINT32_MAX
            if (value > UINT32_MAX) return false;
#endif
            settingsFlash.put(settingItem->address + startAddressSaveOffset, static_cast<uint32_t>(value));
            break;
        }
		case DOUBLE:
			settingsFlash.put(settingItem->address + startAddressSaveOffset, setting->getDouble());
			break;
		case STRING:
			writeString(settingItem->address + startAddressSaveOffset, setting->getLength(), setting->c_str());
			break;
		}

        return true;
	}
WSettingItem* firstSetting = nullptr;
WSettingItem* lastSetting = nullptr;

private:
    // BSSID starts at byte 504. Wi-Fi and MQTT extensions occupy later offsets.
    static constexpr int settingsEnd = LEGACY_EEPROM_SIZE - 8;
    static constexpr uint8_t startAddressSaveOffset = 2;
    uint8_t startAddressReadOffset = startAddressSaveOffset;
    // One null flag followed by a terminated string or a native scalar.
    static size_t snapshotSize(WProperty* property) {
        return 1 + (property->getType() == STRING ? property->getLength() + 1U : sizeof(WPropertyValue));
    }
    char* snapshot = nullptr;
    bool updating = false;

    void closeStorage(bool saved, bool attempted = true) {
        // end() retries dirty writes. Reload first after failure to avoid a hidden retry.
        if (!saved) {
            settingsFlash.begin(EEPROM_SIZE);
            if (attempted) {
                writesEnabled = false;
                log->error(F("Settings write failed; autosaves disabled until a complete network save succeeds"));
            }
        }
        settingsFlash.end();
    }

    bool stageSettings() {
        int address = 0;
        for (const WSettingItem* item = firstSetting; item; item = item->next) {
            const WSettingItem field{item->value, address, nullptr};
            if (!save(&field)) return false;
            address += item->value->getLength();
        }
        settingsFlash.write(0, FLAG_OPTIONS_NETWORK_CURRENT);
#ifdef MINIMAL
        // The bridge owns only network fields. Preserve the existing application version.
        if (!_settingsNetworkIsCurrent) settingsFlash.write(1, 0xFF);
#else
        settingsFlash.write(1, appSettingsFlag);
#endif
        return true;
    }

    // Migration may compact the layout. Publish its addresses only after commit.
    void adoptSavedLayout() {
        currentAddress = 0;
        for (WSettingItem* item = firstSetting; item; item = item->next) {
            item->address = currentAddress;
            currentAddress += item->value->getLength();
        }
        startAddressReadOffset = startAddressSaveOffset;
        _settingsNetworkIsCurrent = true;
        _settingsNeedsUpdate = false;
    }

	WLog* log;
	byte appSettingsFlag;
	bool _existsSettingsNetwork, _existsSettingsApplication;
	bool _settingsNetworkIsCurrent, _settingsApplicationIsCurrent;
	bool _settingsNeedsUpdate;
	unsigned int _networkSettingsVersion;
	unsigned int _applicationSettingsVersion;
	int currentAddress=0;

    void readStringAt(WEepromAddress address, WProperty* property) {
        // Legacy fields can fill all 255 bytes without a terminator.
        char data[UINT8_MAX + 1];
        const int length = property->getLength();
        int i = 0;
        for (; i < length; ++i) {
            data[i] = static_cast<char>(settingsFlash.read(address.value + i));
            if (!data[i]) break;
        }
        // An erased legacy field has no terminator. Keep its registered default.
        if (length && i == length) {
            int prefix = 0;
            while (prefix < length && static_cast<uint8_t>(data[prefix]) == 0xff) ++prefix;
            if (prefix == length) return;
        }
        data[i] = 0;
        property->setString(data);
    }

	void writeString(int address, byte length, const char* value) {
        writeStringAt(WEepromAddress(address), length, value);
    }

    void writeStringAt(WEepromAddress address, byte length, const char* value) {
		size_t size = strlen(value);
		if (size > length) {
			size = length;
		}
		for (size_t i = 0; i < size; i++) {
			settingsFlash.write(address.value + static_cast<int>(i), value[i]);
		}
		if (size < length) {
			settingsFlash.write(address.value + static_cast<int>(size), '\0');
		}
	}

};

#endif
