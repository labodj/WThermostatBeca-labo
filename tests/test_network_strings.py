"""Legacy network values survive migration without moving existing EEPROM fields."""
import unittest

import native_support as native
from native_support import BECA, NETWORK, method


class NetworkStringTests(unittest.TestCase):
    compile_run = native.NativeTests.compile_run

    def test_extension_roundtrip_prefix_binding_validation_and_failure(self):
        source = r'''
#define TEST_FORM_COPY_FAILURE
#include "properties.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WStringProperty.h"
#include "lib/WAdapter/WAdapter/WNetworkStrings.h"
int main(){
 EEPROM.bytes.fill(0xff);for(unsigned i=504;i<640;++i)EEPROM.bytes[i]=byte(i);
 const auto before=EEPROM.bytes;
 String values[]={String(std::string(32,'h')),String(std::string(32,'u')),String(std::string(64,'p')),String(std::string(64,'t'))};
 std::string prefixes[4];const char* legacy[4];
 for(unsigned i=0;i<4;++i){prefixes[i]=values[i].substr(0,WNetworkStrings::legacyLength(i));legacy[i]=prefixes[i].c_str();}
 WNetworkStrings first;assert(first.save(values));
 for(unsigned i=0;i<640;++i)assert(EEPROM.bytes[i]==before[i]);
 assert(EEPROM.bytes.back()==before.back());
 WNetworkStrings loaded;assert(loaded.loadAndMigrate(legacy,nullptr));
 for(unsigned i=0;i<4;++i)assert(!strcmp(loaded.get(i,legacy[i]),values[i].c_str()));
 unsigned commits=EEPROM.commits;assert(first.save(values)&&EEPROM.commits==commits);
 assert(!*loaded.get(4,"invalid")&&!*loaded.get(UINT_MAX,"invalid"));
 WNetworkStrings failing;
 String::failCopyOf=values[2].c_str();
 assert(!failing.loadAndMigrate(legacy,nullptr)&&!failing.available()&&failing.canRetry());
 for(unsigned i=0;i<4;++i)assert(!*failing.get(i,legacy[i]));
 String::failCopyOf=nullptr;
 assert(failing.loadAndMigrate(legacy,nullptr)&&failing.available());
 for(unsigned i=0;i<4;++i)assert(!strcmp(failing.get(i,legacy[i]),values[i].c_str()));
 EEPROM.bytes.fill(0xff);
 const char* old[]={values[0].c_str(),values[1].c_str(),values[2].c_str(),values[3].c_str()};
 String::failCopyOf=old[2];WNetworkStrings migrated;
 assert(!migrated.loadAndMigrate(legacy,&old)&&!migrated.available()&&migrated.canRetry());
 String::failCopyOf=nullptr;
 assert(migrated.loadAndMigrate(legacy,nullptr));
 for(unsigned i=0;i<4;++i)assert(!strcmp(migrated.get(i,legacy[i]),values[i].c_str()));
 for(unsigned i=504;i<640;++i)EEPROM.bytes[i]=before[i];
 const auto saved=EEPROM.bytes;values[2]=String(std::string(65,'x'));assert(!first.save(values)&&EEPROM.bytes==saved);
 values[2]=String("ab\0cd",5);assert(!first.save(values)&&EEPROM.bytes==saved);
 legacy[3]="different";assert(loaded.loadAndMigrate(legacy,nullptr));
 assert(!strcmp(loaded.get(3,legacy[3]),"different")&&!strcmp(loaded.get(2,legacy[2]),std::string(64,'p').c_str()));
 EEPROM.bytes[660]^=1;assert(loaded.loadAndMigrate(legacy,nullptr));assert(!strcmp(loaded.get(2,legacy[2]),legacy[2]));
 EEPROM.bytes=saved;EEPROM.bytes[642]=2;assert(loaded.loadAndMigrate(legacy,nullptr));assert(!strcmp(loaded.get(0,legacy[0]),legacy[0]));
 EEPROM.bytes=saved;String shorter[]={"room","user","secret","room/topic"};assert(first.save(shorter));
 for(unsigned i=640;i<844;++i)assert(EEPROM.bytes[i]==0xff);
 for(unsigned i=0;i<640;++i)assert(EEPROM.bytes[i]==before[i]);
 puts("PASS full values, prefix binding, checksums, limits, erasure and legacy bytes");
}
'''
        self.compile_run(source, 'network_string_record')

    def test_unterminated_migration_field_preserves_the_complete_image(self):
        self.compile_run(r'''
#include <memory>
#include "properties.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WNetworkStrings.h"
int main() {
    EEPROM.bytes.fill(0xa5);
    const auto original = EEPROM.bytes;
    const auto commits = EEPROM.commits;
    const char* prefixes[] = {"device", "user", "password", "topic"};
    // Earlier valid fields can already have been copied to the local record.
    std::string full[] = {std::string(32, 'd'), std::string(32, 'u'), std::string(64, 'p'), std::string(64, 't')};
    for (unsigned field = 0; field < 4; ++field) {
        const char* previous[] = {full[0].c_str(), full[1].c_str(), full[2].c_str(), full[3].c_str()};
        // Allocate exactly the field width with no terminator or accessible byte after it.
        const size_t width = full[field].size() + 1;
        std::unique_ptr<char[]> unterminated(new char[width]);
        memset(unterminated.get(), 'x', width);
        previous[field] = unterminated.get();
        WNetworkStrings strings;
        assert(!strings.loadAndMigrate(prefixes, &previous));
        assert(!strings.available() && !strings.canRetry());
        assert(EEPROM.bytes == original && EEPROM.commits == commits);
    }
}
''', 'network_string_unterminated')

    def test_real_network_loader_migrates_old_values_and_preserves_identity(self):
        text = NETWORK.read_text()
        constants = text[text.index('const byte NETBITS1_MQTT'):text.index('\n#ifdef DEBUG', text.index('const byte NETBITS1_MQTT'))]
        constants += '\n' + '\n'.join(line for line in text.splitlines() if line.startswith('const char* DEFAULT_TOPIC_'))
        source = r'''
#include "properties.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WStringProperty.h"
#include "lib/WAdapter/WAdapter/WNetworkStrings.h"
#include "lib/WAdapter/WAdapter/WWifiPassword.h"
''' + constants + r'''
struct Probe{
 Print output;WLog logger{0,0,&output};WLog*wlog=&logger;WSettings*settings=nullptr,*settingsOld=nullptr;
 WProperty*idx=nullptr,*ssid=nullptr,*mqttBaseTopic=nullptr,*staticIp=nullptr,*subnetMask=nullptr,*gateway=nullptr,*dns1=nullptr,*dns2=nullptr;
 byte activeNetworkFlags=0;
 WNetworkStrings networkStrings;String extendedWifiPassword;bool wifiPasswordReady=false;byte bssid[6]{};bool bssidLocked=false;
 Probe(bool expected=true){settings=new WSettings(wlog,0xf1,false);
  if(settings->getNetworkSettingsVersion()!=NETWORKSETTINGS_CURRENT||settings->getApplicationSettingsVersion()!=0xf1)settingsOld=new WSettings(wlog,0xf1,true);
  assert(loadSettings()==expected);}
 ~Probe(){delete settingsOld;delete settings;}
 String getClientName(bool){return "default-room";}String getMacAddress(){return "AA:BB:CC:DD:EE:FF";}
 std::nullptr_t mqttClient=nullptr;void disconnectMqtt(){assert(false);}
 bool isSupportingWebThing(){return true;}
 void deleteSettingsOld(){delete settingsOld;settingsOld=nullptr;}
'''
        for name in ['loadSettings', 'getIdx', 'getSsid', 'getPassword', 'getMqttUser', 'getMqttPassword', 'getMqttTopic', 'getMqttServer', 'getMqttPort', 'getStaticIp', 'getSubnetMask', 'getGateway', 'getDns1', 'getDns2', 'isSupportingMqtt', 'isSupportingMqttHASS', 'isSupportingMqttSingleValues', 'isSupportingApFallback', 'isStaticIpEnabled', 'loadBssid']:
            source += method(NETWORK, name) + '\n'
        source += '};\nstruct Beca{Probe*network;\n' + method(BECA, 'discoveryId') + r'''
};
const std::string name(32,'h'),user(32,'u'),password(64,'p'),topic(64,'t');
void legacy(){
 EEPROM.bytes.fill(0xff);EEPROM.commitOk=true;EEPROM.bytes[0]=0xf0;unsigned at=1;
 auto field=[&](const std::string& text,unsigned size){for(unsigned i=0;i<size;++i)EEPROM.bytes[at+i]=i<text.size()?byte(text[i]):0;at+=size;};
 field(name,32);field("room-wifi",32);field("wifi-password",32);EEPROM.bytes[at++]=3;
 field("broker.local",32);field("1883",4);field(user,32);field(password,64);field(topic,64);
 EEPROM.bytes[at]=0xa7;EEPROM.bytes[504]=0xb5;for(unsigned i=0;i<6;++i)EEPROM.bytes[505+i]=i+2;
}
int main(){
 EEPROM.bytes.fill(0xff);EEPROM.commitOk=true;
 {Probe p(false);assert(strlen(p.getSsid())==0&&strlen(p.getPassword())==0);}
 legacy();const auto original=EEPROM.bytes;
 for(unsigned flags=0;flags<128;++flags){
  EEPROM.bytes=original; EEPROM.bytes[97]=flags; Probe p;
  assert(p.isSupportingMqtt()==bool(flags&NETBITS1_MQTT));
  assert(p.isSupportingMqttHASS()==bool(flags&NETBITS1_HASS));
  assert(p.isSupportingMqttSingleValues()==bool(flags&NETBITS1_MQTTSINGLEVALUES));
  assert(p.isSupportingApFallback()==bool(flags&NETBITS1_APFALLBACK));
  assert(p.isStaticIpEnabled()==bool(flags&NETBITS1_STATIC_IP));
  p.settings->setByte(PROP_NETBITS1,0);assert(p.activeNetworkFlags==flags);
 }
 EEPROM.bytes=original;
 {Probe p;assert(p.settings->writesEnabled);
  assert(p.getIdx()==name&&p.getMqttUser()==user&&p.getMqttPassword()==password&&p.getMqttTopic()==topic);
  Beca b{&p};assert(b.discoveryId("_climate")==String(name+"_climate"));
  for(unsigned i=0;i<640;++i)assert(EEPROM.bytes[i]==original[i]);
  p.settingsOld->setByte("app-marker",0);assert(p.settingsOld->getByte("app-marker")==0xa7);
  p.settings->setByte("app-marker",p.settingsOld->getByte("app-marker"));p.settings->save();
  assert(p.bssidLocked&&p.bssid[0]==2&&!strcmp(p.getPassword(),"wifi-password"));
 }
 const auto migratedImage=EEPROM.bytes;
 const unsigned migratedCommits=EEPROM.commits;
 {Probe p;assert(p.settingsOld==nullptr);p.settings->setByte("app-marker",0);
  assert(p.settings->getByte("app-marker")==0xa7&&p.getIdx()==name&&p.getMqttUser()==user);
  assert(p.getMqttPassword()==password&&p.getMqttTopic()==topic);
  assert(!strcmp(p.getSsid(),"room-wifi")&&!strcmp(p.getPassword(),"wifi-password"));
  assert(!strcmp(p.getMqttServer(),"broker.local")&&!strcmp(p.getMqttPort(),"1883"));
  assert(p.bssidLocked&&p.bssid[0]==2&&p.bssid[5]==7);
  Beca b{&p};assert(b.discoveryId("_climate")==String(name+"_climate"));}
 assert(EEPROM.bytes==migratedImage&&EEPROM.commits==migratedCommits);
 legacy();const auto failed=EEPROM.bytes;EEPROM.commitOk=false;
 {Probe p;assert(!p.settings->writesEnabled&&p.getIdx()==name&&p.getMqttPassword()==password);
  p.settings->setByte(PROP_NETBITS1,0);p.settings->save();
  for(unsigned i=0;i<640;++i)assert(EEPROM.bytes[i]==failed[i]);}
 EEPROM.commitOk=true;{Probe p;assert(p.settings->writesEnabled&&p.getIdx()==name&&p.getMqttPassword()==password);}
 puts("PASS actual legacy loader, app offset, identity, full MQTT credentials, BSSID and failed-migration write guard");
}
'''
        self.compile_run(source, 'network_string_migration')
