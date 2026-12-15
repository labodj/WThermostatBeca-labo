#ifndef W_PROPERTY_H
#define W_PROPERTY_H

#include "WArguments.h"
#include <utility>
#include <Arduino.h>
#include "WJson.h"
#include "WJsonEncoding.h"
#include <cerrno>
#include <cmath>
#include <climits>


const char* STR_MINIMUM PROGMEM = "minimum";
const char* STR_MAXIMUM PROGMEM = "maximum";
const char* STR_CELSIUS PROGMEM = "celsius";
const char* STRPROP_TRUE PROGMEM = "true";
const char* STRPROP_FALSE PROGMEM = "false";
const char* STRPROP_TITLE PROGMEM = "title";
const char* STRPROP_TYPE PROGMEM = "type";
const char* STRPROP_ATTYPE PROGMEM = "@type";
const char* STRPROP_BOOLEAN PROGMEM = "boolean";
const char* STRPROP_NUMBER PROGMEM = "number";
const char* STRPROP_STRING PROGMEM = "string";
const char* STRPROP_READONLY PROGMEM = "readOnly";
const char* STRPROP_UNIT PROGMEM = "unit";
const char* STRPROP_MULTIPLEOF PROGMEM = "multipleOf";
const char* STRPROP_ENUM PROGMEM = "enum";
const char* STRPROP_LINKS PROGMEM = "links";
const char* STRPROP_HREF PROGMEM = "href";
const char* STRPROP_PROPERTIES PROGMEM = "properties";
const char* STRPROP_URI_SEP PROGMEM = "/";

enum WPropertyType : uint8_t {
	BOOLEAN, DOUBLE, INTEGER, LONG, UNSIGNED_LONG, BYTE, STRING
};

enum WPropertyVisibility : uint8_t {
	ALL, NONE, MQTT, WEBTHING
};

union WPropertyValue {
	bool asBoolean;
	double asDouble;
	int asInteger;
	long asLong;
	unsigned long asUnsignedLong;
	byte asByte;
	char* string;
};

class WConstStringProperty {
public:
	WConstStringProperty(const char * str) {
		value = str;
		next = nullptr;
	}
	~WConstStringProperty() {
	}
	const char* c_str() const {
		return value;
	}

	WConstStringProperty* next;
	private:
	const char * value;
};

class WProperty {
public:
	WProperty(const WProperty&) = delete;
	WProperty& operator=(const WProperty&) = delete;
	typedef std::function<void(WProperty* property)> TOnPropertyChange;

	WProperty(const char* id, const char* title, WPropertyType type) {
		initialize(id, title, type, (type == STRING ? 32 : 0));
	}

	WProperty(const char* id, const char* title, WPropertyType type, byte length) {
		initialize(id, title, type, length);
	}

	virtual ~WProperty() {
		// Metadata points to shared string literals, only the value is owned.
		if (type == STRING) {
		    delete[] this->value.string;
		}
		while (firstEnum) {
			WConstStringProperty* item = firstEnum;
			firstEnum = item->next;
			delete item;
		}
	}

	void setOnValueRequest(TOnPropertyChange onValueRequest) {
		this->onValueRequest = std::move(onValueRequest);
	}

	void setOnChange(TOnPropertyChange onChange) {
		this->onChange = std::move(onChange);
	}

	void setDeviceNotification(TOnPropertyChange deviceNotification) {
		this->deviceNotification = std::move(deviceNotification);
	}

	void setSettingsNotification(TOnPropertyChange settingsNotification) {
		this->settingsNotification = std::move(settingsNotification);
	}

	const char* getId() {
		return id;
	}

	const char* getTitle() {
		if (title==nullptr) return id;
		return title;
	}

	WPropertyType getType() {
		return type;
	}

	byte getLength() {
		return length;
	}

	const char* getAtType() {
		return atType;
	}

	bool isNull() {
		return (this->valueNull);
	}

	bool isRequested() {
		return (this->requested);
	}

	void setRequested(bool requested) {
		if ((requested) && (!isNull())) {
			this->requested = true;
		} else {
			this->requested = false;
		}
	}
	void setNull() {
		this->valueNull = true;
	}

	bool isChanged() {
		return (this->changed);
	}

	void setUnChanged() {
		this->changed = false;
	}

	void setChanged() {
		this->changed = true;
	}

#ifndef MINIMAL
    // Keep an explicit MQTT request until both reply topics have been sent.
    bool hasMqttReply() const { return mqttReplyPending; }
    void setMqttReplyPending(bool pending) { mqttReplyPending = pending; }
#endif

	virtual bool canParse(const String& text) {
        return !isReadOnly() && isValidValue(text);
    }

    // Value validation is independent of callbacks changing writability mid-command.
    virtual bool isValidValue(const String& text) {
        // All setters below consume C strings. Never validate just a command prefix.
        if (!text.c_str() || strlen(text.c_str()) != text.length()) return false;
		if (type == STRING) {
			if (text.length() > length) return false;
			if (!firstEnum) return true;
			for (WConstStringProperty* item = firstEnum; item; item = item->next)
				if (text.equals(item->c_str())) return true;
			return false;
		}
		if (type == BOOLEAN) return text.equalsIgnoreCase(STRPROP_TRUE) || text.equalsIgnoreCase(STRPROP_FALSE);
		if (!text.length()) return false;
		char* end;
		errno = 0;
		if (type == DOUBLE) {
			const double number = strtod(text.c_str(), &end);
			return !errno && *end == 0 && end != text.c_str() && std::isfinite(number) &&
				(multipleOf <= 0 || fabs(number / multipleOf - round(number / multipleOf)) < 0.001);
		}
		if (type == UNSIGNED_LONG) {
			const char* first = text.c_str();
            while (isspace(static_cast<unsigned char>(*first))) ++first;
            if (*first == '-') return false;
			const unsigned long number = strtoul(text.c_str(), &end, 10);
			return !errno && *end == 0 && end != text.c_str() && number <= UINT32_MAX;
		}
		const long number = strtol(text.c_str(), &end, 10);
		if (errno || *end || end == text.c_str()) return false;
		if (type == BYTE) return number >= 0 && number <= 255;
		if (type == INTEGER) return number >= -32768 && number <= 32767;
		return type == LONG && number >= INT32_MIN && number <= INT32_MAX;
	}

	virtual bool parse(const String& value) {
		if (canParse(value)) {
			switch (getType()) {
				case BOOLEAN: {
					setBoolean(value.equalsIgnoreCase(STRPROP_TRUE));
					return true;
				}
				case DOUBLE: {
					setDouble(value.toDouble());
					return true;
				}
				case INTEGER: {
					setInteger(static_cast<int>(value.toInt()));
					return true;
				}
				case LONG: {
					setLong(value.toInt());
					return true;
				}
				case UNSIGNED_LONG: {
					setUnsignedLong(strtoul(value.c_str(), nullptr, 10));
					return true;
				}
				case BYTE: {
                    setByte(static_cast<byte>(value.toInt())); // canParse checked 0..255.
					return true;
				}
				case STRING: {
                // Refresh derived values (notably the MCU preset) before
                // comparing. A stale match would silently drop a command.
                requestValue();
					setString(value.c_str());
					return true;
				}
			}
	
		}
		return false;
	}

	bool getBoolean() {
		if (type != BOOLEAN) return false;
		requestValue();
		return (!this->valueNull ? this->value.asBoolean : false);
	}

	void setBoolean(bool newValue) {
		if (type != BOOLEAN) {
			return;
		}
		bool changed = ((this->valueNull) || (this->value.asBoolean != newValue));
		if (changed) {
			WPropertyValue valueB;
			valueB.asBoolean = newValue;
			this->setValue(valueB);
		}
		afterSet();
	}

	void toggleBoolean() {
		if (type != BOOLEAN) {
			return;
		}
		setBoolean(!getBoolean());
	}

	double getDouble() {
		if (type != DOUBLE) return 0.0;
		requestValue();
		return (!this->valueNull ? this->value.asDouble : 0.0);
	}

	static bool isEqual(double a, double b, double precision) {
        return isEqualWithin(a, b, WTolerance(precision));
    }

    static bool isEqualWithin(double a, double b, WTolerance precision) {
        double diff = a - b;
        return ((diff < precision.value) && (-diff < precision.value));
    }

	void setDouble(double newValue) {
		if (type != DOUBLE) {
			return;
		}
		bool changed = ((this->valueNull) || (!isEqual(this->value.asDouble, newValue, 0.01)));
		if (changed) {
			WPropertyValue valueB;
			valueB.asDouble = newValue;
			this->setValue(valueB);
		}
		afterSet();
	}

	bool equalsDouble(double number) {
		return (type == DOUBLE && !this->valueNull && (isEqual(this->value.asDouble, number, 0.01)));
	}

	int getInteger() {
		if (type != INTEGER) return 0;
		requestValue();
		return (!this->valueNull ? this->value.asInteger : 0);
	}

	void setInteger(int newValue) {
		if (type != INTEGER) {
			return;
		}
		bool changed = ((this->valueNull) || (this->value.asInteger != newValue));
		if (changed) {
			WPropertyValue valueB;
			valueB.asInteger = newValue;
			this->setValue(valueB);
		}
		afterSet();
	}

	long getLong() {
		if (type != LONG) return 0;
		requestValue();
		return (!this->valueNull ? this->value.asLong : 0);
	}

	void setLong(long newValue) {
		if (type != LONG) {
			return;
		}
		bool changed = ((this->valueNull) || (this->value.asLong != newValue));
		if (changed) {
			WPropertyValue valueB;
			valueB.asLong = newValue;
			this->setValue(valueB);
		}
		afterSet();
	}

	unsigned long getUnsignedLong() {
		if (type != UNSIGNED_LONG) return 0;
		requestValue();
		return (!this->valueNull ? this->value.asUnsignedLong : 0);
	}

	void setUnsignedLong(unsigned long newValue) {
		if (type != UNSIGNED_LONG) {
			return;
		}
		bool changed = ((this->valueNull) || (this->value.asUnsignedLong != newValue));
		if (changed) {
			WPropertyValue valueB;
			valueB.asUnsignedLong = newValue;
			this->setValue(valueB);
		}
		afterSet();
	}

	bool equalsInteger(int number) {
		return (type == INTEGER && !this->valueNull && (this->value.asInteger == number));
	}

	bool equalsLong(long number) {
		return (type == LONG && !this->valueNull && (this->value.asLong == number));
	}

	bool equalsString(const char* toCompare) {
		return type == STRING && !valueNull && toCompare && strcmp(value.string, toCompare) == 0;
	}

	bool equalsUnsignedLong(unsigned long number) {
		return (type == UNSIGNED_LONG && !this->valueNull && (this->value.asUnsignedLong == number));
	}

	byte getByte() {
		if (type != BYTE) return 0;
		requestValue();
		return (!this->valueNull ? this->value.asByte : 0x00);
	}

	void setByte(byte newValue) {
		if (type != BYTE) {
			return;
		}
		bool changed = ((this->valueNull) || (this->value.asByte != newValue));
		if (changed) {
			WPropertyValue valueB;
			valueB.asByte = newValue;
			this->setValue(valueB);
		}
		afterSet();
	}

	bool equalsByte(byte number) {
		return (type == BYTE && !this->valueNull && (this->value.asByte == number));
	}

	const char* c_str() {
		if (type != STRING) return "";
		requestValue();
		return value.string;
	}

	WPropertyValue getValue() {
	    return this->value;
	}

	void setString(const char* newValue) {
		if (type != STRING) {
			return;
		}
		// Compare only the bytes the property can retain. An overlong but
		// unchanged value must not re-trigger autosaves and device commands.
		bool changed = (this->valueNull != (newValue == nullptr)) ||
			(newValue && strncmp(value.string, newValue, length) != 0);
		if (changed) {
			if (newValue != nullptr) {
				const size_t l = strnlen(newValue, length);
				memmove(value.string, newValue, l);
				value.string[l] = '\0';
				this->valueNull = false;
			} else {
				value.string[0] = '\0';
				this->valueNull = true;
			}
			this->changed = true;
			valueChanged();
			notify();
		}
		afterSet();
	}

	bool isReadOnly() {
		return readOnly;
	}

	void setReadOnly(bool readOnly) {
		this->readOnly = readOnly;
	}

	const char* getUnit() {
		return unit;
	}

	void setUnit(const char* unit) {
		this->unit = unit;
	}

	double getMultipleOf() {
		return multipleOf;
	}

	void setMultipleOf(double multipleOf) {
		this->multipleOf = multipleOf;
	}

	virtual String toString() {
		switch (getType()) {
		case BOOLEAN:
			return String( (getBoolean() ? STRPROP_TRUE : STRPROP_FALSE));
			break;
		case DOUBLE: {
            const double number = getDouble();
            char text[32];
            const char* special = WJsonEncoding::exceptionalDouble(number, text);
            return special ? String(special) : String(number);
        }
		case INTEGER:
			return String(getInteger());
			break;
		case LONG:
			return String(getLong());
			break;
		case UNSIGNED_LONG:
			return String(getUnsignedLong());
			break;
		case BYTE:
			return String(getByte());
			break;
		case STRING:
			return String(c_str());
			break;
		}
		return String("");
	}

    const char* mqttValue(String& formatted) {
        // Getters may refresh the property on demand. Check availability afterwards.
        if (getType() == STRING) {
            const char* text = c_str();
            return isNull() ? nullptr : text;
        }
        formatted = toString();
        return isNull() || !formatted.length() ? nullptr : formatted.c_str();
    }

	virtual void toJsonValue(WJson* json, bool onlyValue=false) {
		const char* memberName = (onlyValue ? nullptr : getId());
		switch (getType()) {
		case BOOLEAN:
			json->propertyBoolean(memberName, getBoolean());
			break;
		case DOUBLE: {
            const double reading = getDouble();
            if (isNull()) json->propertyNull(memberName);
            else json->propertyDouble(memberName, reading);
			break;
        }
		case INTEGER:
			json->propertyInteger(memberName, getInteger());
			break;
		case LONG:
			json->propertyLong(memberName, getLong());
			break;
		case UNSIGNED_LONG:
			json->propertyUnsignedLong(memberName, getUnsignedLong());
			break;
		case BYTE:
			json->propertyByte(memberName, getByte());
			break;
		case STRING: {
            const char* text = c_str();
            if (isNull()) json->propertyNull(memberName);
            else json->propertyString(memberName, text);
			break;
        }
		}
	}

	virtual void toJsonStructure(WJson* json, const char* memberName, const char* deviceHRef) {
        writeJsonStructure(json, WJsonName(memberName), deviceHRef);
    }

    void writeJsonStructure(WJson* json, WJsonName memberName, const char* deviceHRef) {
		json->beginObject(memberName.value);
		//title
		if (this->getTitle() && strlen(this->getTitle())) {
			json->propertyString(STRPROP_TITLE, getTitle());
		}
		//type
		switch (this->getType()) {
		case BOOLEAN:
			json->propertyString(STRPROP_TYPE, STRPROP_BOOLEAN);
			break;
		case DOUBLE:
		case INTEGER:
		case LONG:
		case UNSIGNED_LONG:
		case BYTE:
			json->propertyString(STRPROP_TYPE, STRPROP_NUMBER);
			break;
		default:
			json->propertyString(STRPROP_TYPE, STRPROP_STRING);
			break;
		}
		//readOnly
		if (this->isReadOnly()) {
			json->propertyBoolean(STRPROP_READONLY, true);
		}
		//unit
		if (this->getUnit() && strlen(this->getUnit())) {
			json->propertyString(STRPROP_UNIT, (this->getUnit() ? this->getUnit() : ""));
		}
		//multipleOf
		if (this->getMultipleOf() > 0.0) {
			json->propertyDouble(STRPROP_MULTIPLEOF, this->getMultipleOf());
		}
		//enum
		if (hasEnum()) {
			json->beginArray(STRPROP_ENUM);
			WConstStringProperty* propE = this->firstEnum;
			while (propE != nullptr) {
				switch (this->getType()) {
				case STRING:
					json->string(propE->c_str());
					break;
				default:
					break;
				}
				propE = propE->next;
			}
			json->endArray();
		}
		//aType
		if (this->getAtType() && strlen(this->getAtType())) {
			json->propertyString(STRPROP_ATTYPE, (this->getAtType() ?  this->getAtType() : ""));
		}
		toJsonStructureAdditionalParameters(json);
		json->beginArray(STRPROP_LINKS);
		json->beginObject();
		json->propertyString(STRPROP_HREF, deviceHRef, STRPROP_URI_SEP, STRPROP_PROPERTIES, STRPROP_URI_SEP, this->getId());
		json->endObject();
		json->endArray();

		json->endObject();
	}

	WProperty* next;

	void addEnumString(const char* enumString) {
		if (type != STRING) {
			return;
		}
		WConstStringProperty* valueE = new WConstStringProperty(enumString);
		this->addEnum(valueE);
	}

	void addEnum(WConstStringProperty* propEnum) {
		WConstStringProperty* lastEnum = firstEnum;
		while ((lastEnum != nullptr) && (lastEnum->next != nullptr)) {
			lastEnum = lastEnum->next;
		}
		if (lastEnum != nullptr) {
			lastEnum->next = propEnum;
		} else {
			firstEnum = propEnum;
		}
	}

    const WConstStringProperty* enumValues() const { return firstEnum; }

	bool hasEnum() {
		return (firstEnum != nullptr);
	}

	WPropertyVisibility getVisibility() {
		return visibility;
	}

	void setVisibility(WPropertyVisibility visibility) {
		this->visibility = visibility;
	}

	bool isVisible(WPropertyVisibility visibility) {
		return ((this->visibility == ALL) || (this->visibility == visibility));
	}

	void setAtType(const char* atType) {
		this->atType = atType;
	}

	void setMqttSendChangedValues(bool val) {
		this->mqttSendChangedValues = val;
	}
	bool isMqttSendChangedValues() {
		return this->mqttSendChangedValues;
	}

	void setSuppressOnChange(bool val=true) {
		this->suppressOnChange=val;
	}

protected:
	const char* atType;

	void initialize(const char* id, const char* title, WPropertyType type, byte length) {
        initializeFields(id, WTextTitle(title), type, length);
    }

    void initializeFields(const char* id, WTextTitle title, WPropertyType type, byte length) {
		this->id = id;
		this->title = title.value;
		this->type = type;
		this->visibility = ALL;
		this->mqttSendChangedValues = false;
		this->valueNull = true;
		this->changed = true;
		this->requested = false;
		this->valueRequesting = false;
		this->suppressOnChange = false;
		this->notifying = false;
		this->readOnly = false;
		this->atType = nullptr;
		this->unit = nullptr;
		this->multipleOf = 0.0;
		this->onChange = nullptr;
		this->deviceNotification = nullptr;
		this->settingsNotification = nullptr;
		this->next = nullptr;
		switch (type) {
		case STRING:
			this->length = length;
			value.string = new char[length + 1];
			value.string[0] = '\0';
			break;
		case DOUBLE:
			this->length = sizeof(double);
			break;
		case INTEGER:
			this->length = 2;
			break;
		case LONG:
			case UNSIGNED_LONG:
			this->length = 4;
			break;
		case BYTE:
		case BOOLEAN:
			this->length = 1;
			break;
		}
	}

	void setValue(WPropertyValue newValue) {
		this->value = newValue;
		this->valueNull = false;
		this->changed = true;
		valueChanged();
		notify();
	}

	virtual void valueChanged() {
	}

	virtual void toJsonStructureAdditionalParameters(WJson* json) {

	}

private:
	const char* id;
	const char* title;
	const char* unit;
	double multipleOf;
	TOnPropertyChange onChange;
	TOnPropertyChange onValueRequest;
	TOnPropertyChange deviceNotification;
	TOnPropertyChange settingsNotification;
	WPropertyValue value = {false};
	WConstStringProperty* firstEnum = nullptr;

	// Keep byte-sized metadata together to avoid alignment holes on the ESP8266.
	WPropertyType type;
	WPropertyVisibility visibility;
	byte length;
	bool mqttSendChangedValues;
	bool readOnly;
	bool valueNull;
	bool changed;
	bool requested;
	bool valueRequesting;
	bool suppressOnChange;
	bool notifying;
#ifndef MINIMAL
    bool mqttReplyPending = false;
#endif

	void notify() {
		// Linked properties can update each other. Let the outer notification
		// deliver the final value once instead of recursively entering callbacks.
		if (!valueRequesting && !notifying) {
			notifying = true;
			if (onChange  && !suppressOnChange) {
				onChange(this);
			}
			if (deviceNotification) {
				deviceNotification(this);
			}
			if (settingsNotification) {
				settingsNotification(this);
			}
			notifying = false;
		}
		if (suppressOnChange) suppressOnChange=false;
	}


	void afterSet() {
		if (suppressOnChange) suppressOnChange=false;
	}


	void requestValue() {
		if (!notifying && !valueRequesting && onValueRequest) {
			valueRequesting = true;
			onValueRequest(this);
			valueRequesting = false;
		}
	}

};

// One per request, never stored on a device. Dependent writes (e.g. a
// setpoint after leaving ECO) can be postponed until the other setters ran.
struct WWritePlan {
    WProperty* last = nullptr;
    uint16_t flags = 0;
    bool ready = true;
};

struct WWritePolicy {
    virtual bool planWrite(WProperty* property, const char*, WWritePlan&) {
        return !property->isReadOnly();
    }

protected:
    ~WWritePolicy() = default;
};

#endif
