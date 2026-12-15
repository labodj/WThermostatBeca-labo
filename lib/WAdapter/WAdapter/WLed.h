#ifndef W_LED_H
#define W_LED_H

#include "WPin.h"

class WLed: public WPin {
public:
	WLed(int ledPin)
		: WPin(ledPin, OUTPUT) {
		this->blinkMillis = 0;
		this->ledOn = false;
		if (this->isInitialized()) {
			digitalWrite(this->getPin(), HIGH);
		}
	}

	bool isOn() {
		return (this->getProperty() != nullptr ? this->getProperty()->getBoolean() : this->ledOn);
	}

	void setOn(bool ledOn) {
		if (this->getProperty() != nullptr) {
			this->getProperty()->setBoolean(ledOn);
		} else if (ledOn != isOn()) {
			this->ledOn = ledOn;
		}
		blinkOn = false;
		lastBlinkOn = 0;
	}

	void setOn(bool ledOn, unsigned long blinkMillis) {
		if ((this->isOn()) && (this->blinkMillis != blinkMillis)) {
			this->setOn(false);
		}
		this->blinkMillis = blinkMillis;
		this->setOn(ledOn);
	}

	void on() {
		setOn(true);
	}

	void off() {
		setOn(false);
	}

	void toggle() {
		setOn(!isOn());
	}

	bool isBlinking() {
		return (this->blinkMillis > 0);
	}

	void loop(unsigned long now) override {
		if (isOn()) {
			if (isBlinking()) {
				if ((lastBlinkOn == 0) || (now - lastBlinkOn > this->blinkMillis)) {
					blinkOn = !blinkOn;
					lastBlinkOn = now;
					digitalWrite(this->getPin(), blinkOn ? LOW : HIGH);
				}
			} else {
				digitalWrite(this->getPin(), LOW);
			}
		} else {
			//switchoff
			digitalWrite(this->getPin(), HIGH);
		}
	}

private:
	bool ledOn = false, blinkOn = false;
	unsigned long blinkMillis = 0, lastBlinkOn = 0;
};

#endif
