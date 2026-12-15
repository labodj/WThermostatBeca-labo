#ifndef WEB_THING_HTML_PAGES_H
#define WEB_THING_HTML_PAGES_H

#include "Arduino.h"
#include "WStringStream.h"
#include "WCheckedPrint.h"
#include "cstrreplace.h"

const char* HTTP_SELECTED PROGMEM = "selected";
const char* HTTP_CHECKED PROGMEM = "checked";
const char* HTTP_NONE PROGMEM = "none";
const char* HTTP_BLOCK PROGMEM = "block";
const char* HTTP_TRUE PROGMEM = "true";
const char* HTTP_FALSE PROGMEM = "false";

const static char HTTP_HEAD_BEGIN[] PROGMEM =
    "<!DOCTYPE html>"
    "<html lang='en'>"
    "<head>"
    "<meta charset=\"utf-8\">"
#ifndef MINIMAL
    "<link rel='icon' href='/favicon.ico' type='image/svg+xml'>"
#endif
    "<meta name='viewport' content='width=device-width, initial-scale=1'>"
    "<title>%s - %s</title>";

const static char HTTP_HEAD_STYLE[]              PROGMEM = "<link rel=\"stylesheet\" href=\"/css?d5-%s\">";

const static char HTTP_HEAD_SCRIPT[]             PROGMEM = "<script defer src=\"/js?d5-%s\"></script>";

const static char HTTP_HEAD_END[] PROGMEM =
    "</head>"
    "<body>"
    "<main id='bodyDiv'>";

const static char HTTP_BODY_END[] PROGMEM =
    "</main>"
    "</body>"
    "</html>";



const static char HTTP_BUTTON_BEGIN[] PROGMEM =
    "<div>"
    "<form action='/%s' method='%s'>";

const static char HTTP_CSRF_INPUT[] PROGMEM = "<input type='hidden' name='csrf' value='%s'>";

const static char HTTP_BUTTON_END[] PROGMEM =
    "<button type='submit'>%s</button>"
    "</form>"
    "</div>";

const static char HTTP_PAGE_CONFIGURATION_STATIC_IP_BEGIN[] PROGMEM =
    "<div id='staticIpGroup'>";

const static char HTTP_PAGE_CONFIGURATION_STATIC_IP_END[] PROGMEM =
    "</div>";

const static char HTTP_PAGE_CONFIGURATION_MQTT_BEGIN[] PROGMEM =
    "<div id='mqttGroup'>";

const static char HTTP_PAGE_CONFIGURATION_MQTT_END[] PROGMEM =
    "</div>";

const static char HTTP_PAGE_CONFIGURATION_OPTION[] PROGMEM =
    "<div>"
    "<label>"
    "<input type='checkbox' name='%s' value='true' %s %s>"
    " %s"
    "</label>"
    "</div>";

const static char HTTP_PAGE_CONFIIGURATION_OPTION_MQTTHASS[] PROGMEM = "Home Assistant discovery";
const static char HTTP_PAGE_CONFIIGURATION_OPTION_MQTT[] PROGMEM = "Support MQTT";
const static char HTTP_PAGE_CONFIIGURATION_OPTION_APFALLBACK[] PROGMEM = "Open a recovery access point if Wi-Fi fails";
const static char HTTP_PAGE_CONFIIGURATION_OPTION_MQTTSINGLEVALUES[] PROGMEM = "Also publish each property separately";

const static char HTTP_PAGE_CONFIIGURATION_OPTION_STATIC_IP[] PROGMEM = "Enable static IP configuration";

const static char HTTP_SAVED[] PROGMEM =
    "<div>"
    "%s"
    "</div>"
    "<div>"
    "%s"
    "</div>";

const static char HTTP_HOME_BUTTON[] PROGMEM =
    "<div>"
    "<form action='/config' method='get'>"
    "<button type='submit'>Back to Home</button>"
    "</form>"
    "</div>";

const static char HTTP_FORM_FIRMWARE[] PROGMEM =
    "<p>Downgrading to WThermostat older than 1.23 loses saved settings.</p>"
    "<form method='post' action='/firmware' enctype='multipart/form-data' onsubmit=\"disableBtn('fw')\">"
    "<input type='hidden' name='csrf' value='%s'>"
    "<div>"
    "<label>Firmware file (.bin or .bin.gz)<input type='file' accept='.bin,.gz' name='update' required></label>"
    "</div>"
    "<div>"
    "<button type='submit' id=\"fw\">Update firmware</button>"
    "</div>"
    "</form>";

// Firefox can restore edited fields on reload before deferred scripts run.
// Compare drafts with the values sent by this controller, even without JS.
const static char HTTP_CONFIG_PAGE_BEGIN[] PROGMEM =
    "<form method='post' action='/save_%s' autocomplete='off'>"
    "<input type='hidden' name='csrf' value='%s'>";

const static char HTTP_TEXT_FIELD[] PROGMEM =
    "<div>"
    "<label>%s<input type='text' name='%s' maxlength='%d' value='%s'></label>"
    "</div>";

const static char HTTP_TEXT_FIELD_INTEGER[] PROGMEM =
    "<div>"
    "<label>%s<input type='text' inputmode='numeric' name='%s' maxlength='%d' value='%d'></label>"
    "</div>";

const static char HTTP_PASSWORD_FIELD[] PROGMEM =
    "<div>"
    "<label>%s<input type='password' name='%s' id='%s' maxlength='64' value='' autocomplete='new-password' aria-describedby='%s-help'></label>"
    "<label><input type='checkbox' onclick=\"sp('%s')\"> Show password</label>"
    "</div>";

const static char HTTP_CHECKBOX[] PROGMEM =
    "<div>"
    "<label>"
    "<input type='checkbox' name='%s' value='true' %s>%s"
    "</label>"
    "</div>";

const static char HTTP_CHECKBOX_OPTION[] PROGMEM =
    "<div>"
    "<label>"
    "%s<br>"
    "<input type='checkbox' id='%s' name='%s' value='true' %s onclick='%s'>%s"
    "</label>"
    "</div>";

const static char HTTP_COMBOBOX_BEGIN[] PROGMEM =
    "<div>"
    "<label>%s<select name='%s'>";
const static char HTTP_COMBOBOX_ITEM[] PROGMEM =
    "<option value='%s' %s>%s</option>";
const static char HTTP_COMBOBOX_END[] PROGMEM =
    "</select></label>"
    "</div>";

const static char HTTP_CONFIG_SAVE_BUTTON[] PROGMEM =
    "<div>"
    "<button type='submit'>Save configuration</button>"
    "</div>"
    "</form>";
const static char HTTP_CONFIG_SAVEANDREBOOT_BUTTON[] PROGMEM =
    "<div>"
    "<button type='submit'>Save config and reboot</button>"
    "</div>"
    "</form>";
const static char HTTP_THERM_INFO[] PROGMEM =
    "<br>"
    " If you have any questions see documentation at<br>"
    "<a href=\"https://github.com/labodj/WThermostatBeca-labo/blob/master/Configuration.md\" target=\"_blank\" rel=\"noopener\">Configuration documentation (opens a new tab)</a>"
    "<br>"
    "<br>";
const static char HTTP_THERM_DEADZONE[] PROGMEM =
    "<small>Hint: Set this paramter to the same value which is confired at thermostat settings. Value between 1 and 5 degree Celsius, default is 1. If you do not have the Relay Hardware hack we need to know this"
    " setting to calculate the state of the Heating Relay</small><br>"
    "</form>";


#ifndef MINIMAL
// Same gauge and target marker as Home. Served directly from flash.
static const char DIAL_ICON[] PROGMEM =
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 32 32'>"
    "<rect width='32' height='32' rx='8' fill='#172125'/>"
    "<path d='M9 24a10 10 0 1 1 14 0' fill='none' stroke='#ffab69' stroke-width='4'/>"
    "<circle cx='22' cy='9' r='4' fill='white'/></svg>";
#endif
const char* STR_BYTE PROGMEM = " Byte";

void htmlTableRowTitle(WCheckedPrint* page,  char const* title){
	page->print(F("<tr><th scope='row'>"));
	page->print(title);
	page->print(F("</th><td>"));
}
void htmlTableRowTitle(WCheckedPrint* page,  const __FlashStringHelper * title){
	page->print(F("<tr><th scope='row'>"));
	page->print(title);
	page->print(F("</th><td>"));
}

void htmlTableRowEnd(WCheckedPrint* page){
	page->print(F("</td></tr>"));
}

char* htmlEscape(const char* text) {
    if (!text) text = "";
    char* escaped = static_cast<char*>(malloc(strlen(text) * 6 + 1));
    if (!escaped) return nullptr;
    char* out = escaped;
    for (const char* p = text; *p; ++p) {
        const char* entity = *p == '&' ? "&amp;" : *p == '<' ? "&lt;" : *p == '>' ? "&gt;" :
                             *p == '\'' ? "&#39;" : *p == '"' ? "&quot;" : nullptr;
        if (entity) { const size_t size = strlen(entity); memcpy(out, entity, size); out += size; }
        else *out++ = *p;
    }
    *out = 0;
    return escaped;
}

String htmlEscapedString(const char* text) {
    char* escaped = htmlEscape(text);
    String result = escaped ? escaped : "";
    free(escaped);
    return result;
}

#endif
