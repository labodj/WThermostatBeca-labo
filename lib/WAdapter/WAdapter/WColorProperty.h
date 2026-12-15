#ifndef W_COLOR_PROPERTY_H
#define W_COLOR_PROPERTY_H

#include "WProperty.h"
#include <new>


const char* ATTYPE_COLOR PROGMEM = "ColorProperty";

class WColorProperty: public WProperty {
public:
	WColorProperty(const char* id, const char* title, byte red, byte green, byte blue)
	: WProperty(id, title, STRING, 7), changeValue(false), red(0), green(0), blue(0) {
		this->atType = ATTYPE_COLOR;
		this->setRGB(red, green, blue);
		this->changeValue = false;
	}

	byte getRed() {
		return this->red;
	}

	byte getGreen() {
		return this->green;
	}

	byte getBlue() {
		return this->blue;
	}

    void setRGB(byte red, byte green, byte blue) {
        if (this->red == red && this->green == green && this->blue == blue &&
            !isNull() && isHexColor(getValue().string)) return;
        this->red = red;
        this->green = green;
        this->blue = blue;
        char text[8];
        formatRGB(text);
        this->changeValue = true;
        setString(text);
        this->changeValue = false;
    }

    const char* createRGBString() {
        // Legacy API: the caller owns the returned array.
        char* text = new (std::nothrow) char[8];
        if (text) formatRGB(text);
        return text;
    }

    void parseRGBString() {
        const char* text = c_str();
        if (!isHexColor(text)) return;
        const unsigned long rgb = strtoul(text + 1, nullptr, 16);
        red = static_cast<byte>(rgb >> 16U);
        green = static_cast<byte>(rgb >> 8U);
        blue = static_cast<byte>(rgb);
    }

    bool isValidValue(const String& value) override {
        if (value.startsWith("#")) return value.length() == 7 && isHexColor(value.c_str());
		if (!value.startsWith("rgb(") || !value.endsWith(")")) return false;
		const char* cursor = value.c_str() + 4;
		for (unsigned i = 0; i < 3; ++i) {
			if (!isdigit(static_cast<unsigned char>(*cursor))) return false;
			char* end;
			errno = 0;
			const long component = strtol(cursor, &end, 10);
			if (errno || component > 255 || *end != (i < 2 ? ',' : ')')) return false;
			cursor = end + 1;
		}
		return *cursor == 0;
	}

	bool parse(const String& value) override {
		if (!canParse(value)) return false;
		if (value.startsWith("#")) {
			setString(value.c_str());
		} else {
			byte components[3];
			const char* cursor = value.c_str() + 4;
			for (unsigned i = 0; i < 3; ++i) {
				char* end;
				components[i] = static_cast<byte>(strtol(cursor, &end, 10));
				cursor = end + 1;
			}
			setRGB(components[0], components[1], components[2]);
		}
		return true;
	}


protected:
	virtual void valueChanged() override {
		if (!changeValue) {
			parseRGBString();
		}
	}
private:
    static bool isHexColor(const char* text) {
        if (!text || *text != '#') return false;
        for (unsigned i = 1; i <= 6; ++i)
            if (!isxdigit(static_cast<unsigned char>(text[i]))) return false;
        return text[7] == 0;
    }

    void formatRGB(char* text) const {
        snprintf(text, 8, "#%02x%02x%02x", static_cast<unsigned>(red),
                 static_cast<unsigned>(green), static_cast<unsigned>(blue));
    }

	bool changeValue;
	byte red, green, blue;
};

#endif
