"""EEPROM layout, version flags and stored value compatibility."""
import unittest

import native_support as native
from native_support import BECA, NETWORK, enum_definition


class StorageLayoutTests(unittest.TestCase):
    compile_run = native.NativeTests.compile_run

    def test_reserved_words_preserve_legacy_bytes_through_compaction(self):
        self.compile_run(r'''
#include "properties.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WSettings.h"
int main() {
    Print output; WLog log(0,0,&output);
    // Historical network widths. The 66 clock bytes precede the application tail.
    struct Layout { byte flag; int network; };
    for (Layout source : {Layout{FLAG_OPTIONS_NETWORK_V1,229},
                          Layout{FLAG_OPTIONS_NETWORK_V2,304},
                          Layout{FLAG_OPTIONS_NETWORK_V3,273}}) {
        EEPROM.bytes.fill(0xa5);
        EEPROM.bytes[0] = source.flag;
        EEPROM.bytes[1] = 0xf1;
        const byte tail[] = {
            1, 2, 3,  0, 0x80, 0xff, 7, 0xe9, 0xaa, 0, 0x11,  4, 5,
            6, 0,     0xff, 0, 0x81, 0x70
        };
        memcpy(EEPROM.bytes.data() + 2 + source.network + 66, tail, sizeof(tail));
        auto fields = [](WSettings& store, int prefix) {
            // Stand in for the already loaded network and clock fields.
            store.setString("network1",255,"");
            store.setString("network2",18,"");
            store.setCurrentAddress(prefix);
            store.setString("clock",66,"");
            store.setByte("flag1",0); store.setByte("flag2",0); store.setByte("zone",0);
            store.setUnsignedLong("becares1",UINT32_MAX);
            store.setUnsignedLong("becares5",UINT32_MAX);
            store.setByte("model",0); store.setByte("day",0);
            store.setByte("log",0); store.setByte("weblog",0);
            store.setUnsignedLong("logres1",UINT32_MAX);
        };
        const auto initial = EEPROM.bytes;
        const unsigned commits = EEPROM.commits;
        WSettings store(&log,0xf1,false);
        fields(store, source.network);
        assert(store.getByte("model") == 4 && store.getByte("log") == 6);
        assert(EEPROM.bytes == initial && EEPROM.commits == commits);
        assert(store.save() && store.getCurrentAddress() == 358);
        const unsigned expected = commits + (source.network != 273);
        assert(!memcmp(EEPROM.bytes.data()+341,tail,sizeof(tail)) && EEPROM.commits == expected);
        assert(store.save() && EEPROM.commits == expected);
        auto changed = EEPROM.bytes;
        changed[352] = 7;
        store.setByte("model",7);
        assert(EEPROM.bytes == changed && EEPROM.commits == expected + 1);
        WSettings reboot(&log,0xf1,false);
        fields(reboot,273);
        assert(reboot.getByte("model") == 7 && reboot.beginUpdate() && reboot.endUpdate());
        assert(EEPROM.bytes == changed && EEPROM.commits == expected + 1);
    }
}
''', 'settings_reserved_bytes')

    def test_registered_fields_stop_before_bssid_and_extensions(self):
        self.compile_run(r'''
#include "properties.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WSettings.h"
int main() {
    EEPROM.bytes.fill(0xa5);
    Print output; WLog log(0,0,&output);
    WSettings store(&log,0xf1,false);
    store.reallyReadSettings = false;
    store.setString("first",255,"a");
    store.setString("second",246,"b");
    auto* last = store.setByte("last",23);
    assert(store.save() && EEPROM.bytes[503] == 23);
    const auto before = EEPROM.bytes;
    const unsigned commits = EEPROM.commits;
    auto* extra = store.setByte("extra",1);
    extra->setByte(2);
    assert(!store.save(extra) && !store.save());
    assert(store.beginUpdate());
    last->setByte(0);
    assert(!store.endUpdate() && last->getByte() == 23);
    for (int cursor : {502, -2, INT_MIN, INT_MAX}) {
        WSettings reboot(&log,0xf1,false);
        reboot.setByte("first",0);
        reboot.setCurrentAddress(cursor);
        assert(reboot.setByte("extra",7)->getByte() == 7 && !reboot.writesEnabled);
    }
    assert(EEPROM.bytes == before && EEPROM.commits == commits);
}
''', 'settings_extensions_boundary')

    def test_eeprom_layout_and_roundtrip(self):
        self.compile_run(None, "settings")

    def test_enum_values_and_all_eeprom_version_flags(self):
        source = r'''
#include "properties.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WStringProperty.h"
#include "lib/WAdapter/WAdapter/WSettings.h"
'''
        source += enum_definition(NETWORK, 'wnWifiMode') + enum_definition(BECA, 'mcuNetworkMode')
        source += r'''
static_assert(sizeof(WPropertyType)==1&&sizeof(WPropertyVisibility)==1&&sizeof(wnWifiMode)==1&&sizeof(mcuNetworkMode)==1);
static_assert(BOOLEAN==0&&DOUBLE==1&&INTEGER==2&&LONG==3&&UNSIGNED_LONG==4&&BYTE==5&&STRING==6);
static_assert(ALL==0&&NONE==1&&MQTT==2&&WEBTHING==3);
static_assert(WIFIMODE_UNSET==0&&WIFIMODE_STATION==1&&WIFIMODE_AP==2&&WIFIMODE_FALLBACK==3);
static_assert(MCU_NETWORKMODE_SMARTCONFIG==0&&MCU_NETWORKMODE_APCONFIG==1&&MCU_NETWORKMODE_NOTCONNECTED==2&&
    MCU_NETWORKMODE_CONNECTED==3&&MCU_NETWORKMODE_CONNECTEDCLOUD==4&&MCU_NETWORKMODE_POWERSAVE==5);
int main(){
    Print output;WLog log(0,0,&output);
    for(unsigned flag=0;flag<256;++flag){
        EEPROM.bytes.fill(0xa5);EEPROM.bytes[0]=flag;EEPROM.bytes[1]=0xf1;const auto before=EEPROM.bytes;
        WSettings settings(&log,0xf1,false);
        const bool known=flag>=FLAG_OPTIONS_NETWORK_V1&&flag<=FLAG_OPTIONS_NETWORK_V3;
        assert(settings.existsSettingsNetwork()==known&&settings.getSettingsApplicationIsCurrent()==known);
        const unsigned expected=flag==FLAG_OPTIONS_NETWORK_V1?NETWORKSETTINGS_PRE_FAS123:
            flag==FLAG_OPTIONS_NETWORK_V2?NETWORKSETTINGS_PR2:flag==FLAG_OPTIONS_NETWORK_V3?NETWORKSETTINGS_CURRENT:NETWORKSETTINGS_UNKNOWN;
        assert(settings.getNetworkSettingsVersion()==expected);
        assert(settings.settingsNeedsUpdate()==(flag!=FLAG_OPTIONS_NETWORK_CURRENT));
        assert(settings.getSettingsNetworkIsCurrent()==(flag==FLAG_OPTIONS_NETWORK_V3));
        assert(EEPROM.bytes==before);
    }
    puts("PASS compact enum values and all 256 EEPROM version flags, without writes");
}
'''
        self.compile_run(source, 'medium_enums_settings')

    def test_numeric_fields_match_legacy_bytes_and_reject_truncation(self):
        self.compile_run(r'''
#include "properties.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WSettings.h"
#include <climits>
int main() {
    EEPROM.bytes.fill(0xff);
    Print output; WLog log(0, 0, &output);
    WSettings store(&log, 0xf1, false);
    store.reallyReadSettings = false;
    auto* i = store.setInteger("i", INT16_MIN);
    auto* l = store.setLong("l", INT32_MIN);
    auto* u = store.setUnsignedLong("u", UINT32_MAX);
    auto* tail = store.setInteger("tail", 0);
    assert(store.save());
    const byte expected[] = {0, 0x80, 0, 0, 0, 0x80, 0xff, 0xff, 0xff, 0xff};
    assert(!memcmp(EEPROM.bytes.data() + 2, expected, sizeof(expected)));
    const auto snapshot = EEPROM.bytes;
    const auto commits = EEPROM.commits;
    for (int invalid : {INT16_MIN - 1, INT16_MAX + 1}) {
        assert(store.beginUpdate());
        u->setUnsignedLong(0); i->setInteger(invalid);
        assert(!store.endUpdate());
        assert(i->getInteger() == INT16_MIN && u->getUnsignedLong() == UINT32_MAX);
        assert(EEPROM.bytes == snapshot && EEPROM.commits == commits);
    }
#if LONG_MAX > INT32_MAX
    for (long invalid : {long(INT32_MIN) - 1L, long(INT32_MAX) + 1L}) {
        assert(store.beginUpdate()); l->setLong(invalid); assert(!store.endUpdate());
        assert(EEPROM.bytes == snapshot && l->getLong() == INT32_MIN);
    }
    assert(store.beginUpdate()); u->setUnsignedLong(1UL + UINT32_MAX); assert(!store.endUpdate());
    assert(EEPROM.bytes == snapshot && u->getUnsignedLong() == UINT32_MAX);
#endif
    assert(store.beginUpdate());
    i->setInteger(-1); tail->setInteger(32768);
    assert(!store.endUpdate() && EEPROM.bytes == snapshot && EEPROM.commits == commits);
    assert(i->getInteger() == INT16_MIN && tail->getInteger() == 0);
    tail->setInteger(-32769);
    assert(!store.save() && !store.save(tail) && EEPROM.bytes == snapshot);
    tail->setInteger(1);
    assert(EEPROM.bytes[12] == 1 && store.save());
    {
        WSettings loaded(&log, 0xf1, false);
        assert(loaded.setInteger("i", 0)->getInteger() == INT16_MIN);
        assert(loaded.setLong("l", 0)->getLong() == INT32_MIN);
        assert(loaded.setUnsignedLong("u", 0)->getUnsignedLong() == UINT32_MAX);
    }
    unsigned samples = 0;
    l->setOnValueRequest([&](WProperty* v) { v->setLong(++samples == 1 ? 0x12345678 : -1); });
    assert(store.save() && samples == 1);
    const byte sampled[] = {0x78, 0x56, 0x34, 0x12};
    assert(!memcmp(EEPROM.bytes.data() + 4, sampled, sizeof(sampled)));
    l->setOnValueRequest(nullptr);
    i->setInteger(INT16_MAX); l->setLong(INT32_MAX);
    const auto stable = EEPROM.commits;
    assert(store.save() && EEPROM.commits == stable);
    WSettings reboot(&log, 0xf1, false);
    assert(reboot.setInteger("i", 0)->getInteger() == INT16_MAX);
    assert(reboot.setLong("l", 0)->getLong() == INT32_MAX);
    assert(reboot.setUnsignedLong("u", 0)->getUnsignedLong() == UINT32_MAX);
}
''', 'numeric_settings')

    def test_legacy_reader_does_not_shift_reopened_numeric_fields(self):
        self.compile_run(r'''
#include "properties.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WSettings.h"
int main() {
    for (bool transaction : {false, true}) {
        EEPROM.bytes.fill(0xff);
        EEPROM.bytes[0] = STORED_FLAG_OLD;
        EEPROM.bytes[1] = 0xfe; EEPROM.bytes[2] = 0x80;
        Print output; WLog log(0, 0, &output);
        WSettings legacy(&log, 0xf1, true);
        assert(legacy.setInteger("first", 0)->getInteger() == -32514);
        if (transaction) { assert(legacy.beginUpdate()); assert(legacy.endUpdate()); }
        else assert(legacy.save());
        assert(EEPROM.bytes[1] == 0xf1 && EEPROM.bytes[2] == 0xfe && EEPROM.bytes[3] == 0x80);
        WSettings reopened(&log, 0xf1, false);
        assert(reopened.setInteger("first", 0)->getInteger() == -32514);
        assert(legacy.setInteger("next", 0)->getInteger() == -1);
    }
}
''', 'legacy_numeric_offset')

    def test_migration_publishes_offsets_only_after_commit(self):
        self.compile_run(r'''
#include "properties.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WSettings.h"
int main() {
    for (bool transaction : {false, true}) {
        EEPROM.bytes.fill(0xff);
        EEPROM.bytes[0] = FLAG_OPTIONS_NETWORK_V2;
        EEPROM.bytes[1] = 0xf1;
        // An old network layout placed application fields after a longer prefix.
        EEPROM.bytes[12] = 0x80;
        Print output; WLog log(0, 0, &output);
        WSettings settings(&log, 0xf1, false);
        settings.reallyReadSettings = false;
        settings.setByte("network", 7);
        settings.setCurrentAddress(10);
        settings.reallyReadSettings = true;
        auto* app = settings.setByte("application", 0);
        assert(app->getByte() == 0x80);
        const auto before = EEPROM.bytes;
        EEPROM.failCommits = 1;
        if (transaction) { assert(settings.beginUpdate()); assert(!settings.endUpdate()); }
        else assert(!settings.save());
        assert(EEPROM.bytes == before && settings.getLastSettingsAddress() == 10);
        assert(settings.getCurrentAddress() == 11);
        assert(settings.beginUpdate(true) && settings.endUpdate());
        assert(settings.getLastSettingsAddress() == 1 && settings.getCurrentAddress() == 2);
        auto* next = settings.setInteger("next", 0);
        assert(next->getInteger() == -1);
        next->setInteger(INT16_MIN);
        assert(EEPROM.bytes[4] == 0 && EEPROM.bytes[5] == 0x80);
        WSettings reboot(&log, 0xf1, false);
        assert(reboot.setByte("network", 0)->getByte() == 7);
        assert(reboot.setByte("application", 0)->getByte() == 0x80);
        assert(reboot.setInteger("next", 0)->getInteger() == INT16_MIN);
    }
}
''', 'migration_cursor')

    def test_full_width_and_empty_flash_strings_preserve_adjacent_fields(self):
        self.compile_run(r'''
#include "properties.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WSettings.h"
int main() {
    EEPROM.bytes.fill(0xa5);
    Print output; WLog log(0, 0, &output);
    WSettings store(&log, 0xf1, false);
    store.reallyReadSettings = false;
    store.setString("empty", 0, "");
    const std::string full(255, 'x');
    auto* field = store.setString("full", 255, full.c_str());
    store.setInteger("tail", INT16_MIN);
    assert(store.save());
    assert(!memcmp(EEPROM.bytes.data() + 2, full.data(), full.size()));
    assert(EEPROM.bytes[257] == 0 && EEPROM.bytes[258] == 128 && EEPROM.bytes[259] == 0xa5);
    {
        WSettings reboot(&log, 0xf1, false);
        assert(!*reboot.setString("empty", 0, "")->c_str());
        assert(full == reboot.setString("full", 255, "")->c_str());
        assert(reboot.setInteger("tail", 0)->getInteger() == INT16_MIN);
    }
    field->setString("q");
    auto writes = EEPROM.commits;
    assert(store.save() && writes == EEPROM.commits);
    WSettings reboot(&log, 0xf1, false);
    reboot.setString("empty", 0, "");
    assert(!strcmp(reboot.setString("full", 255, "")->c_str(), "q"));
    assert(reboot.setInteger("tail", 0)->getInteger() == INT16_MIN);
}
''', 'flash_string_width')

    def test_erased_string_retains_default_only_when_every_byte_is_erased(self):
        self.compile_run(r'''
#include "properties.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WSettings.h"
int main() {
    EEPROM.bytes.fill(0xff);
    EEPROM.bytes[0] = FLAG_OPTIONS_NETWORK_CURRENT;
    EEPROM.bytes[1] = 0xf1;
    // The first field uses all 255 bytes. Exercise both terminated and full-width SSIDs.
    const unsigned start = 2 + 255;
    EEPROM.bytes[start + 1] = 'a';
    EEPROM.bytes[start + 2] = 0;
    EEPROM.bytes[start + 4] = 'b';
    EEPROM.bytes[start + 5] = 0;
    const auto original = EEPROM.bytes;
    Print stream; WLog log(0,0,&stream); WSettings settings(&log,0xf1,false);
    assert(!strcmp(settings.setString("erased",255,"1883")->c_str(),"1883"));
    assert(!memcmp(settings.setString("terminated",3,"")->c_str(),"\xff" "a",3));
    assert(!strcmp(settings.setString("full",2,"")->c_str(),"\xff" "b"));
    assert(!strcmp(settings.setString("empty",1,"default")->c_str(),""));
    assert(EEPROM.bytes == original);
}
''', "erased_string")
