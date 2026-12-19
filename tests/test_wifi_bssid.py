"""Exercise the actual Wi-Fi handlers and EEPROM extension without a radio."""
import re
import unittest

import native_support as native
from native_support import NETWORK, ROOT, method


class BssidTests(unittest.TestCase):
    compile_run = native.NativeTests.compile_run

    def test_lock_validation_reconnect_and_existing_eeprom(self):
        text = NETWORK.read_text()
        constants = text[text.index('const byte NETBITS1_MQTT'):text.index('\n#ifdef DEBUG', text.index('const byte NETBITS1_MQTT'))]
        # Derive every stored field/size from the production registration calls.
        layout = []
        sources = [(method(NETWORK, 'loadSettings'), r'(?<!\w)settings->'),
                   ((ROOT / 'WThermostat/WClock.h').read_text().split('parseTimeZone(this->timeZoneConfig')[0], r'network->getSettings\(\)->'),
                   ((ROOT / 'WThermostat/WBecaDevice.h').read_text().split('this->mcuId =')[0], r'network->getSettings\(\)->'),
                   ((ROOT / 'WThermostat/WLogDevice.h').read_text(), r'network->getSettings\(\)->')]
        for source, receiver in sources:
            for kind, key, length in re.findall(receiver + r'set(String|Byte|UnsignedLong)\((PROP_\w+)(?:,\s*(\d+),)?', source):
                name = key if receiver.startswith('(?') else '"' + key + '"'
                value = '' if receiver.startswith('(?') else f'v{len(layout)}'
                byte_value = 0 if receiver.startswith('(?') else len(layout) + 1
                if kind == 'String':
                    layout.append(f'settings->setString({name},{length},"{value}");')
                elif kind == 'UnsignedLong':
                    layout.append(f'settings->setUnsignedLong({name},UINT32_MAX);')
                else:
                    layout.append(f'settings->setByte({name},{byte_value});')
        network_fields = len(re.findall(r'(?<!\w)settings->set(?:String|Byte)\(PROP_', sources[0][0]))
        self.assertEqual(14, network_fields)
        source = r'''
#define MINIMAL
#define TEST_FORM_COPY_FAILURE
#include "properties.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WStringProperty.h"
#include "lib/WAdapter/WAdapter/WNetworkStrings.h"
#include "lib/WAdapter/WAdapter/WSettings.h"
#include "lib/WAdapter/WAdapter/WWifiPassword.h"
#include <map>
const char* CT_TEXT_PLAIN="text/plain",*FORM_PW_NOCHANGE="___NOCHANGE___";
struct AsyncWebServerRequest{
    std::map<std::string,String> fields;int status=0;
    bool hasParam(const char* name,bool){return fields.count(name);}
    void send(int code,const char*,const char*){status=code;}
    void send_P(int code,const char*,const char*){status=code;}
};
const String& getValueOrEmpty(AsyncWebServerRequest* request,const char* name){
    static const String empty;
    auto it=request->fields.find(name);return it==request->fields.end()?empty:it->second;
}
struct IPAddress{byte octets[4]{};byte operator[](unsigned i){return octets[i];}
 bool fromString(const String& value){unsigned a,b,c,d;char tail;
 if(sscanf(value.c_str(),"%u.%u.%u.%u%c",&a,&b,&c,&d,&tail)!=4||a>255||b>255||c>255||d>255)return false;
 octets[0]=a;octets[1]=b;octets[2]=c;octets[3]=d;return true;}};
struct Wifi{
    void setAutoReconnect(bool enabled){assert(enabled);}
    void hostname(const String&){}
    String lastPassword;bool locked=false;uint8_t selected[6]{};unsigned begins=0;int channel=-1;
    void begin(const char* ssid,const char* password,int ch,const uint8_t* address){
        assert(!strcmp(ssid,"room-wifi"));lastPassword=password;
        locked=address;channel=ch;++begins;if(address)memcpy(selected,address,6);
    }
}WiFi;
'''
        source += constants + r'''
struct Probe{
    Print output;WLog log{0,0,&output};WLog*wlog=&log;
    WSettings storage{&log,0xf1,false};WSettings*settings=&storage;WSettings*settingsOld=nullptr;
    WProperty*idx=nullptr,*ssid=nullptr,*mqttBaseTopic=nullptr;
    byte activeNetworkFlags=0;
    String extendedWifiPassword;bool wifiPasswordReady=true;
    WNetworkStrings networkStrings;
    String removedIdx,removedTopic,restartMessage;unsigned removals=0;
    bool mqttConnected=true;
    bool isSupportingMqtt(){return true;}bool isSupportingMqttHASS(){return true;}
    bool isMqttConnected(){return mqttConnected;}
    bool sendMqttHassAutodiscover(bool remove){assert(remove);++removals;removedIdx=getIdx();removedTopic=getMqttTopic();return true;}
    uint8_t bssid[6]{};bool bssidLocked=false,restarted=false;
    Probe(bool minimal=false){settings->reallyReadSettings=false;
'''
        source += '\n'.join(layout[:network_fields])
        source += 'if(!minimal){' + '\n'.join(layout[network_fields:]) + '}'
        source += r'''
        assert(settings->getCurrentAddress()==(minimal?273:358));
        assert(settings->getCurrentAddress()+2<=LEGACY_EEPROM_SIZE-8);
        idx=settings->getSetting(PROP_IDX);ssid=settings->getSetting(PROP_SSID);mqttBaseTopic=settings->getSetting(PROP_MQTTTOPIC);
        settings->setString(PROP_SSID,"room-wifi");settings->setString(PROP_PASSWORD,"password");
        settings->setString(PROP_MQTTPORT,"1883");settings->setByte(PROP_NETBITS1,NETBITS1_MQTT|NETBITS1_HASS|NETBITS1_RECOVERY_MIGRATED);
    }
    String getHostName(){return "room";}const char*getSsid(){return ssid->c_str();}
    bool isWebServerRunning(){return true;}
    void restart(AsyncWebServerRequest*,const __FlashStringHelper*why){restarted=true;restartMessage=String(why);}
'''
        for name in ['settingsUnavailable', 'ensureNetworkStrings', 'getIdx', 'getMqttUser', 'getMqttPassword', 'getMqttTopic', 'getPassword', 'migrateRecoverySettings', 'getBssid', 'validBssid', 'parseBssid', 'connectWifi', 'loadBssid', 'saveBssid', 'isAuthenticationRequired', 'parseIpv4', 'validOptionalDns', 'validStaticNetwork', 'handleHttpSave']:
            source += method(NETWORK, name) + '\n'
        source += r'''
};
AsyncWebServerRequest request(){
    AsyncWebServerRequest r;
    for(const char* key:{"i","s","p","ms","mo","mu","mp","mt","staticip","subnet","gateway","dns1","dns2"})r.fields[key]="";
    r.fields["s"]="room-wifi";r.fields["p"]="password";r.fields["mo"]="1883";r.fields["mq"]="true";r.fields["mqhass"]="true";
    return r;
}
int main(){
#ifdef MINIMAL
    for (byte oldFlag : {STORED_FLAG_OLDLOW, STORED_FLAG_OLD, FLAG_OPTIONS_NETWORK_V1, FLAG_OPTIONS_NETWORK_V2}) {
        EEPROM.bytes.fill(0x42);EEPROM.bytes[0]=oldFlag;
        Probe bridge(true);WSettings legacy(&bridge.log,0xf1,true);bridge.settingsOld=&legacy;
        const auto before=EEPROM.bytes;auto form=request();bridge.handleHttpSave(&form);
        assert(form.status==409 && !bridge.restarted && EEPROM.bytes==before);
    }
    for (byte appFlag : {byte(0xf0),byte(0xf1),byte(0xff)}) {
        EEPROM.bytes.fill(0xa5);EEPROM.bytes[0]=FLAG_OPTIONS_NETWORK_CURRENT;EEPROM.bytes[1]=appFlag;
        Probe bridge(true);auto form=request();bridge.handleHttpSave(&form);
        assert(bridge.restarted && EEPROM.bytes[1]==appFlag);
        assert(EEPROM.bytes[bridge.settings->getCurrentAddress()+2]==0xa5);
    }
#endif
    EEPROM.bytes.fill(0xff);Probe p;p.settings->save();const auto original=EEPROM.bytes;
    for(const char* field:{"p","i","mu","mp","mt"}){
        auto lowMemory=request();
        const char* value="long-network-field-123456";
        lowMemory.fields[field]=value;
        const unsigned commits=EEPROM.commits;
        String::failCopyOf=value;
        p.handleHttpSave(&lowMemory);
        String::failCopyOf=nullptr;
        assert(lowMemory.status==503 && !p.restarted && EEPROM.commits==commits && EEPROM.bytes==original);
    }
#ifdef MINIMAL
    WSettings afterBridge(&p.log,0xf1,false);
    assert(afterBridge.getSettingsNetworkIsCurrent() && !afterBridge.getSettingsApplicationIsCurrent());
#endif
    p.loadBssid();assert(!p.bssidLocked&&p.getBssid()=="");p.connectWifi();assert(!WiFi.locked&&WiFi.channel==0);
    uint8_t address[6]{};
    for(const char* good:{"02:11:22:33:44:55","aa:bb:cc:dd:ee:ff","00:00:00:00:00:01"})assert(Probe::parseBssid(good,address));
    memset(address,0xa5,6);
    for(const char* bad:{"","00:00:00:00:00:00","FF:FF:FF:FF:FF:FF","01:11:22:33:44:55","02-11-22-33-44-55",
        "02:11:22:33:44:5","02:11:22:33:44:555","02:11:22:33:44:5G"," 02:11:22:33:44:55","02:11:22:33:44:55 ","02:11:22:33:44:é"}){
        assert(!Probe::parseBssid(bad,address));for(byte value:address)assert(value==0xa5);
    }
    assert(Probe::parseBssid("02:11:22:33:44:55",address));assert(p.saveBssid(address,true));
    for(unsigned i=0;i<LEGACY_EEPROM_SIZE-8;++i)assert(EEPROM.bytes[i]==original[i]);assert(EEPROM.bytes.back()==original.back());
    const auto locked=EEPROM.bytes;p.loadBssid();assert(p.bssidLocked&&p.getBssid()=="02:11:22:33:44:55");
    for(unsigned retry=0;retry<5;++retry){WiFi.locked=false;p.connectWifi();assert(WiFi.locked&&WiFi.channel==0&&!memcmp(WiFi.selected,address,6));}
    for(int i=0;i<6;++i)EEPROM.bytes[LEGACY_EEPROM_SIZE-7+i]=0xff;
    p.loadBssid();unsigned begins=WiFi.begins;p.connectWifi();assert(p.bssidLocked&&WiFi.begins==begins);
    assert(p.saveBssid(address,true));p.loadBssid();
    p.settings->save();assert(EEPROM.bytes==locked);
    {Probe minimal(true);minimal.settings->save();assert(EEPROM.bytes==locked);minimal.loadBssid();minimal.connectWifi();assert(WiFi.locked);}
    auto bad=request();bad.fields["bssid"]="FF:FF:FF:FF:FF:FF";unsigned commits=EEPROM.commits;
    p.handleHttpSave(&bad);assert(bad.status==400&&!p.restarted&&EEPROM.bytes==locked&&EEPROM.commits==commits);
    bad=request();bad.fields["bssid"]="02:AA:BB:CC:DD:EE";bad.fields["mo"]="99999";
    p.handleHttpSave(&bad);assert(bad.status==400&&EEPROM.bytes==locked&&EEPROM.commits==commits);
    auto missing=request();p.handleHttpSave(&missing);p.loadBssid();assert(p.getBssid()=="02:11:22:33:44:55");
    auto changed=request();changed.fields["bssid"]="02:aa:bb:cc:dd:ee";p.handleHttpSave(&changed);assert(p.restarted);
    p.loadBssid();assert(p.getBssid()=="02:AA:BB:CC:DD:EE");p.connectWifi();assert(WiFi.locked&&WiFi.selected[1]==0xaa);
    auto clear=request();clear.fields["bssid"]="";p.handleHttpSave(&clear);p.loadBssid();assert(!p.bssidLocked);p.connectWifi();assert(!WiFi.locked);
    for(unsigned i=0;i<LEGACY_EEPROM_SIZE-8;++i)assert(EEPROM.bytes[i]==original[i]);
    auto disable=request();disable.fields["authModePresent"]="1";p.handleHttpSave(&disable);
    assert(!p.isAuthenticationRequired()&&(p.settings->getByte(PROP_NETBITS1)&NETBITS1_AUTH_DISABLED));
    auto legacy=request();p.handleHttpSave(&legacy);assert(!p.isAuthenticationRequired());
    auto enable=request();enable.fields["authModePresent"]="1";enable.fields["authRequired"]="true";p.handleHttpSave(&enable);
    assert(p.isAuthenticationRequired());
    const auto protectedBytes=EEPROM.bytes;
    auto passwordless=request();passwordless.fields["p"]="";p.handleHttpSave(&passwordless);
    assert(passwordless.status==400&&EEPROM.bytes==protectedBytes);
    passwordless=request();passwordless.fields["p"]="";passwordless.fields["authModePresent"]="1";p.handleHttpSave(&passwordless);
    assert(!p.isAuthenticationRequired()&&p.getPassword()[0]==0);
    // Every migrated bit pattern enables fallback exactly once and preserves all other bytes.
    for(unsigned flags=0;flags<64;++flags){
        p.settings->setString(PROP_PASSWORD,"password");p.settings->setByte(PROP_NETBITS1,flags);
        const auto before=EEPROM.bytes;p.activeNetworkFlags=flags;p.migrateRecoverySettings();
        assert(p.activeNetworkFlags==(flags|NETBITS1_APFALLBACK));
        assert(p.settings->getByte(PROP_NETBITS1)==(flags|NETBITS1_APFALLBACK|NETBITS1_RECOVERY_MIGRATED));
        for(unsigned i=0;i<EEPROM.bytes.size();++i)if(i!=82)assert(EEPROM.bytes[i]==before[i]);
        p.settings->setByte(PROP_NETBITS1,(flags|NETBITS1_RECOVERY_MIGRATED)&~NETBITS1_APFALLBACK);
        const auto chosen=EEPROM.bytes;p.migrateRecoverySettings();assert(EEPROM.bytes==chosen);
    }
    p.settings->setString(PROP_PASSWORD,"");p.settings->setByte(PROP_NETBITS1,0);p.migrateRecoverySettings();
    assert(!p.isAuthenticationRequired()&&(p.settings->getByte(PROP_NETBITS1)&NETBITS1_AUTH_DISABLED));
    const String punctuation=" !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~ ";
    for(const String& secret:{String(std::string(8,'a')),String(std::string(32,'b')),String(std::string(33,'c')),String(std::string(63,'d')),String(std::string(64,'A')),
        String("___NOCHANGE___"),punctuation,String("èéàü☃-long-password-012345678901234567890")}){
        auto save=request();save.fields["wifiPasswordMode"]="1";save.fields["p"]=secret;
        p.handleHttpSave(&save);assert(!save.status&&!strcmp(p.getPassword(),secret.c_str()));
        const auto saved=EEPROM.bytes;
        assert(WWifiPassword::load(p.getSsid(),p.settings->getString(PROP_PASSWORD),p.extendedWifiPassword));
        assert(!strcmp(p.getPassword(),secret.c_str()));p.connectWifi();assert(WiFi.lastPassword==secret);
        p.settings->save();assert(EEPROM.bytes==saved);
        auto keep=request();keep.fields["wifiPasswordMode"]="1";keep.fields["keepWifiPassword"]="true";keep.fields["p"]="";
        p.handleHttpSave(&keep);assert(!keep.status&&!strcmp(p.getPassword(),secret.c_str()));
    }
    for(const String& secret:{String(std::string(7,'a')),String(std::string(65,'a')),String(std::string(64,'z')),String("ab\0cd12345",10)}){
        const auto before=EEPROM.bytes;auto invalid=request();invalid.fields["wifiPasswordMode"]="1";invalid.fields["p"]=secret;
        p.handleHttpSave(&invalid);assert(invalid.status==400&&EEPROM.bytes==before);
    }
    {
        auto held=request();held.fields["p"]="abcdefghijklmnopqrstuvwx1234567890-secret";
        p.handleHttpSave(&held);assert(!held.status);
        const auto saved=EEPROM.bytes;const unsigned begins=WiFi.begins;
        p.wifiPasswordReady=false;p.extendedWifiPassword=String();
        String::failCopyOf=held.fields["p"].c_str();
        assert(p.getPassword()==nullptr&&p.isAuthenticationRequired());
        const byte previousFlags=p.settings->getByte(PROP_NETBITS1);
        p.settings->setByte(PROP_NETBITS1,0);p.migrateRecoverySettings();
        assert((p.settings->getByte(PROP_NETBITS1)&NETBITS1_APFALLBACK) && p.isAuthenticationRequired());
        p.settings->setByte(PROP_NETBITS1,previousFlags);
        p.connectWifi();assert(WiFi.begins==begins);
        auto keep=request();keep.fields["p"]="___NOCHANGE___";p.restarted=false;p.handleHttpSave(&keep);
        assert(keep.status==503&&!p.restarted&&EEPROM.bytes==saved);
        String::failCopyOf=nullptr;p.connectWifi();
        assert(WiFi.begins==begins+1&&WiFi.lastPassword==held.fields["p"]&&EEPROM.bytes==saved);
    }
    String loaded;assert(WWifiPassword::load("different-ssid",p.settings->getString(PROP_PASSWORD),loaded)&&!loaded.length());
    EEPROM.bytes[530]^=1;assert(WWifiPassword::load(p.getSsid(),p.settings->getString(PROP_PASSWORD),loaded)&&!loaded.length());
    // Reject routing mistakes before any EEPROM write.
    auto ip=request();ip.fields["staticIpEnabled"]="true";ip.fields["staticip"]="192.168.1.20";
    ip.fields["subnet"]="255.255.255.0";ip.fields["gateway"]="192.168.2.1";
    auto before=EEPROM.bytes;p.handleHttpSave(&ip);assert(ip.status==400&&EEPROM.bytes==before);
    ip.fields["gateway"]="192.168.1.1";ip.status=0;p.handleHttpSave(&ip);assert(!ip.status);
    for(const char* mask:{"0.0.0.0","255.255.0.255","255.255.255.255","255.255.255.254"}){
      ip.status=0;ip.fields["subnet"]=mask;before=EEPROM.bytes;p.handleHttpSave(&ip);assert(ip.status==400&&EEPROM.bytes==before);}
    IPAddress parsed;
    for (const char* bad : {"192..1.20", ".168.1.20", "192.168.1.", "192.168.0001.2"})
        assert(!Probe::parseIpv4(bad, parsed));
    assert(Probe::parseIpv4("192.168.0.20", parsed));
    auto dns=request();dns.fields["staticIpEnabled"]="true";dns.fields["staticip"]="192.168.1.20";
    dns.fields["subnet"]="255.255.255.0";dns.fields["gateway"]="192.168.1.1";dns.fields["dns1"]="192..1.2";
    const auto beforeDns=EEPROM.bytes;p.handleHttpSave(&dns);
    assert(dns.status==400 && EEPROM.bytes==beforeDns);
    assert(!Probe::validStaticNetwork("192.168.1.0","255.255.255.0","192.168.1.1"));
    assert(!Probe::validStaticNetwork("192.168.1.255","255.255.255.0","192.168.1.1"));
    assert(!Probe::validStaticNetwork("192.168.1.1","255.255.255.0","192.168.1.1"));
    // New forms express keep/change separately, so every literal password is usable.
    for(const String& secret:{String("___NOCHANGE___"),String(std::string(64,'q')),String(" \"'&<password>\\")}){
      auto save=request();save.fields["mqttPasswordMode"]="1";save.fields["mp"]=secret;
      save.fields["i"]=String(std::string(32,'h'));save.fields["mu"]=String(std::string(32,'u'));save.fields["mt"]=String(std::string(64,'t'));
      p.handleHttpSave(&save);assert(!save.status&&String(p.getMqttPassword())==secret);
      assert(strlen(p.getIdx())==32&&strlen(p.getMqttUser())==32&&strlen(p.getMqttTopic())==64);
      const char* fields[]={p.idx->c_str(),p.settings->getString(PROP_MQTTUSER),p.settings->getString(PROP_MQTTPASSWORD),p.mqttBaseTopic->c_str()};
      assert(p.networkStrings.loadAndMigrate(fields,nullptr));assert(String(p.getMqttPassword())==secret);
      save.fields["keepMqttPassword"]="true";save.fields["mp"]="";p.handleHttpSave(&save);assert(String(p.getMqttPassword())==secret);
    }
    auto tooLong=request();tooLong.fields["mp"]=String(std::string(65,'p'));before=EEPROM.bytes;
    p.handleHttpSave(&tooLong);assert(tooLong.status==400&&EEPROM.bytes==before);
    auto fail=request();fail.fields["mqttPasswordMode"]="1";fail.fields["mp"]=String(std::string(64,'z'));
    const String oldPassword=p.getMqttPassword();before=EEPROM.bytes;EEPROM.commitOk=false;
    p.handleHttpSave(&fail);assert(fail.status==500&&String(p.getMqttPassword())==oldPassword);
    for(unsigned i=0;i<640;++i)assert(EEPROM.bytes[i]==before[i]);EEPROM.commitOk=true;

    // Raw fields and all extension records share one commit, even when many values change.
    auto whole=request();whole.fields["i"]="new-host";whole.fields["bssid"]="02:55:44:33:22:11";
    whole.fields["p"]=String(std::string(63,'w'));whole.fields["mp"]=String(std::string(64,'m'));
    whole.fields["mu"]=String(std::string(32,'u'));whole.fields["mt"]=String(std::string(64,'t'));
    whole.fields["staticip"]="192.168.1.9";whole.fields["subnet"]="255.255.255.0";whole.fields["gateway"]="192.168.1.1";
    whole.fields["apfb"]="true";whole.fields["authModePresent"]="1";
    const String previousIdx=p.getIdx();
    commits=EEPROM.commits;p.handleHttpSave(&whole);assert(!whole.status&&EEPROM.commits==commits+1);
#ifndef MINIMAL
    assert(p.removedIdx==previousIdx);
    const unsigned afterRename=p.removals;
    auto updated=whole;updated.fields["mt"]="different-base";p.handleHttpSave(&updated);
    assert(!updated.status&&p.removals==afterRename);
    p.handleHttpSave(&whole);assert(p.removals==afterRename);
    auto disabled=whole;disabled.fields["mqhass"]="";p.handleHttpSave(&disabled);
    assert(!disabled.status&&p.removals==afterRename+1&&p.removedIdx=="new-host");
    p.handleHttpSave(&whole);
    p.mqttConnected=false;
    auto offline=whole;offline.fields["ms"]="new-broker";p.handleHttpSave(&offline);
    assert(!offline.status&&p.removals==afterRename+1&&p.restartMessage.indexOf("previous broker")>=0);
    p.mqttConnected=true;p.handleHttpSave(&whole);
#endif
    const auto coherent=EEPROM.bytes;const String wifi=p.getPassword(),mqttSecret=p.getMqttPassword(),identity=p.getIdx();
    auto failure=whole;failure.status=0;failure.fields["i"]="failed-host";failure.fields["p"]=String(std::string(63,'x'));
    failure.fields["mp"]=String(std::string(64,'y'));failure.fields["bssid"]="";
    const unsigned removals=p.removals;
    commits=EEPROM.commits;EEPROM.failCommits=1;p.restarted=false;p.handleHttpSave(&failure);
    assert(p.removals==removals);
    assert(failure.status==500&&!p.restarted&&EEPROM.bytes==coherent&&EEPROM.commits==commits+1);
    assert(String(p.getPassword())==wifi&&String(p.getMqttPassword())==mqttSecret&&String(p.getIdx())==identity);
    p.loadBssid();assert(p.getBssid()=="02:55:44:33:22:11");
    assert(WWifiPassword::load(p.getSsid(),p.settings->getString(PROP_PASSWORD),loaded)&&loaded==wifi);
    const char* restored[]={p.idx->c_str(),p.settings->getString(PROP_MQTTUSER),p.settings->getString(PROP_MQTTPASSWORD),p.mqttBaseTopic->c_str()};
    assert(p.networkStrings.loadAndMigrate(restored,nullptr)&&String(p.getMqttPassword())==mqttSecret);
    puts("PASS BSSID parser, one-commit saves, failed-commit rollback, EEPROM preservation, minimal/normal and reconnect lock");
}
'''
        native.NativeTests().compile_run(source, 'wifi_bssid_minimal')
        native.NativeTests().compile_run(source.replace('#define MINIMAL', ''), 'wifi_bssid_normal')

    def test_production_retry_uses_locked_connection(self):
        text = NETWORK.read_text()
        self.assertEqual(1, text.count('WiFi.begin('))
        self.assertIn('retryStation(now);', method(NETWORK, 'loop'))
        self.assertIn('connectWifi();', method(NETWORK, 'retryStation'))
        self.assertIn('WiFi.setAutoReconnect(true)', method(NETWORK, 'connectWifi'))
        self.assertIn('loadBssid();', method(NETWORK, 'loadSettings'))

    def test_legacy_layouts_do_not_reach_bssid_extension(self):
        from test_network_strings import NetworkStringTests

        # Mount each actual layout. Changing a field width, dropping an obsolete
        # topic or moving the first application byte must fail this test.
        source = NetworkStringTests.loader() + r'''
int main(){
    struct Layout{byte flag, header, id; unsigned bytes;};
    const Layout images[] = {
        {0x59,1,32,325}, {0x62,1,32,325}, {0x63,1,32,357}, {0xf0,1,32,293},
        {0x64,2,16,229}, {0x65,2,16,304}, {0x66,2,16,273}
    };
    for (const auto& layout : images) for (byte app : {0xf0,0xf1}) {
        EEPROM.bytes.fill(0xff);
        EEPROM.bytes[0]=layout.flag;
        if(layout.header==2)EEPROM.bytes[1]=app;
        auto* base=EEPROM.bytes.data()+layout.header;
        memset(base,0,layout.bytes);
        memcpy(base,"unit",4);memcpy(base+layout.id,"wifi",4);
        base[layout.bytes]=0xb7;
        EEPROM.bytes[504]=0xb5;
        for(unsigned i=0;i<6;++i)EEPROM.bytes[505+i]=2+i;
        Probe p;
        auto* reader=p.settingsOld?p.settingsOld:p.settings;
        const unsigned end=reader->getCurrentAddress();
        assert(end==layout.bytes);
        assert(end+layout.header+66+13+6<=504); // clock, thermostat, logging
        assert(!strcmp(p.getIdx(),"unit")&&!strcmp(p.getSsid(),"wifi"));
        assert(p.bssidLocked&&p.bssid[0]==2&&p.bssid[5]==7);
        if(reader->reallyReadSettings) {
            reader->setByte("marker",0);
            assert(reader->getByte("marker")==0xb7);
        }
    }
}
'''
        native.NativeTests().compile_run(source, 'legacy_bssid_boundaries')
    def test_optional_field_and_connected_ap_are_visible(self):
        from render_ui import render_pages
        from test_ui_rendering import Document
        pages = render_pages()
        fields = {attrs.get('name'): attrs for _, attrs, _ in Document(pages['/wifi']).fields}
        self.assertEqual('17', fields['bssid']['maxlength'])
        self.assertEqual('', fields['bssid']['value'])
        self.assertNotIn('required', fields['bssid'])
        self.assertIn('Connected AP BSSID:', pages['/info'])
        self.assertIn('02:11:22:33:44:55', pages['/info'])

    def test_bssid_recovery_ap_transition_and_retry(self):
        text = NETWORK.read_text()
        start = text.index('#ifdef DEBUG\nconst int maxApRunTimeMinutes')
        constants = text[start:text.index('WiFiEventHandler', start)]
        loop = method(NETWORK, 'loop')
        self.assertIn('updateWifiRecovery(now);', loop)
        self.assertLess(loop.index('retryStation(now);'), loop.index('serviceWifiStatus();'))
        transition = loop[loop.index('if (wifiModeDesired!=wifiModeRunning)'):loop.index('retryStation(now);')]
        source = r'''
#include "Arduino.h"
const int WL_CONNECTED=3,WIFI_STA=1,WIFI_AP=2,WIFI_AP_STA=3;
const char*CONFIG_PASSWORD="fixture-ap-key";
struct IPAddress{uint32_t value;IPAddress(uint32_t v=0):value(v){}IPAddress(byte a,byte b,byte c,byte d):value(a|(b<<8)|(c<<16)|(uint32_t(d)<<24)){}
 byte operator[](unsigned i)const{return value>>(i*8);}operator uint32_t()const{return value;}
 bool fromString(const char* s){unsigned a,b,c,d;if(sscanf(s,"%u.%u.%u.%u",&a,&b,&c,&d)!=4)return false;*this=IPAddress(a,b,c,d);return true;}};
 struct Wifi{int connected=0,modeValue=0;unsigned aps=0,disconnects=0;bool selectedLock=false,apOk=true;byte selected[6]{};
 unsigned configArguments=0,begins=0,cycles=0;bool configOk=true;
 void disconnect(bool off,bool erase){assert(off&&!erase);++cycles;modeValue&=~WIFI_STA;}
 template<class...T>bool config(IPAddress ip,T... rest){
    configArguments=uint32_t(ip) ? 1+sizeof...(rest) : 0;
    return configOk;
 }
 void setAutoReconnect(bool enabled){assert(enabled);}
    void hostname(const String&){}
 IPAddress ip{192,168,1,20},apIp{192,168,4,1};
 int status(){return connected;}void disconnect(){++disconnects;}void softAPdisconnect(bool=false){}bool mode(int m){modeValue=m;return true;}
 bool softAP(const char*,const char*){++aps;return apOk;}IPAddress softAPIP(){return apIp;}IPAddress localIP(){return ip;}IPAddress subnetMask(){return IPAddress(255,255,255,0);}
 bool softAPConfig(IPAddress ip,IPAddress,IPAddress){apIp=ip;return true;}
 void begin(const char*,const char*,int channel,const uint8_t* bssid){assert(channel==0);++begins;selectedLock=bssid;if(bssid)memcpy(selected,bssid,6);}
}WiFi;
struct ip4_addr_t{uint32_t addr;};struct eth_addr{};
struct netif{netif*next=nullptr;ip4_addr_t ip{WiFi.ip},gateway{IPAddress(192,168,1,1)};};
netif station;netif*netif_list=&station;bool cachedGateway=true;unsigned arpRequests=0;
uint32_t ip4_addr_get_u32(const ip4_addr_t*p){return p->addr;}bool ip4_addr_isany_val(ip4_addr_t ip){return !ip.addr;}
const ip4_addr_t*netif_ip4_addr(netif*p){return &p->ip;}const ip4_addr_t*netif_ip4_gw(netif*p){return &p->gateway;}
int etharp_find_addr(netif*,const ip4_addr_t*,eth_addr**,const ip4_addr_t**){return cachedGateway?0:-1;}
void etharp_request(netif*,const ip4_addr_t*){++arpRequests;}
enum class DNSReplyCode{NoError};
struct DNSServer{void setErrorReplyCode(DNSReplyCode){}bool start(int,const char*,IPAddress){return true;}};
struct Log{template<class...T>void warning(T...){}template<class...T>void notice(T...){}template<class...T>void trace(T...){}};
'''+constants+r'''
struct Probe{
 Log logger;Log*wlog=&logger;bool bssidLocked=true,fallback=false,updating=false,settingsFound=true,staticIp=false;
 wnWifiMode wifiModeRunning=WIFIMODE_STATION,wifiModeDesired=WIFIMODE_STATION;
 unsigned long wifiOfflineSince=0,apStartedAt=0,lastWifiConnect=0,mqttRetryInterval=0;
 uint8_t stationAttempts=0;
 unsigned long gatewayLastCheck=0,gatewayLastSeen=0,recoveryApStartedAt=0,localRecoveryStartedAt=0;
 bool recoveryApActive=false,localRecoveryActive=false,configApRetryPending=false;
 DNSServer*dnsApServer=nullptr;uint8_t bssid[6]={2,0x11,0x22,0x33,0x44,0x55};
 ~Probe(){deleteDnsApServer();}void deleteDnsApServer(){delete dnsApServer;dnsApServer=nullptr;}
 bool isSupportingApFallback(){return fallback;}bool isUpdateRunning(){return updating;}bool isStaticIpEnabled(){return staticIp;}const char*getStaticIp(){return "192.168.4.20";}const char*getSubnetMask(){return "255.255.0.0";}
 unsigned losses=0,mdns=0,notifications=0;int lastWifiStatus=-1;
 uint32_t stationAddress=0;bool addressPending=false;
 const char*gateway="192.168.4.1",*dns1="",*dns2="";
 const char*getGateway(){return gateway;}const char*getDns1(){return dns1;}const char*getDns2(){return dns2;}
 void mqttWifiLost(){++losses;}void logHeap(const char*){}String getClientName(bool){return "fixture";}
 void startMDNS(){++mdns;}void notify(bool){++notifications;}
 bool ensureNetworkStrings(){return true;}String getHostName(){return "fixture";}const char*getSsid(){return "fixture-ssid";}const char*getPassword(){return "fixture-password";}
'''
        for name in ['updateWifiRecovery', 'gatewayReachable', 'parseIpv4', 'startApDns', 'startRecoveryAp', 'stopRecoveryAp', 'startLocalRecovery', 'getBssid', 'validBssid', 'parseBssid', 'connectWifi', 'configureStation', 'retryStation', 'serviceWifiStatus']:
            source += method(NETWORK, name) + '\n'
        source += 'void transition(unsigned long now){' + transition + '}\n};\n'
        source += r'''
int main(){
    // The local HTTP socket can keep working while the SDK cycles through
    // WL_DISCONNECTED (7) and WL_WRONG_PASSWORD (6) on each new begin().
    for (bool withAp : {false,true}) {
        WiFi=Wifi{};
        Probe stalled;
        stalled.recoveryApActive=withAp;
        const unsigned long base=ULONG_MAX-30000UL;
        for (unsigned i=0;i<3;i++) {
            const unsigned long now=base+20001UL*i;
            WiFi.connected=7;
            stalled.retryStation(now);
            WiFi.connected=6;
            stalled.retryStation(now+2400UL);
            stalled.retryStation(now+19999UL);
            assert(WiFi.begins==i+1 && !WiFi.cycles);
        }
        // A fresh start must preserve the credentials, selected AP, and recovery AP.
        stalled.retryStation(base+60003UL);
        assert(WiFi.cycles==1 && WiFi.begins==3);
        assert(WiFi.modeValue==(withAp?WIFI_AP:0));
        stalled.retryStation(base+60053UL);
        assert(WiFi.begins==4 && WiFi.selectedLock && !memcmp(WiFi.selected,stalled.bssid,6));
        assert(WiFi.modeValue==(withAp?WIFI_AP_STA:WIFI_STA));
        WiFi.connected=WL_CONNECTED;
        stalled.retryStation(base+60103UL);
        stalled.retryStation(base+160103UL);
        assert(WiFi.begins==4 && WiFi.cycles==1);
    }
    // Missing DHCP, an active update and a healthy link must not trigger a reset.
    WiFi=Wifi{};
    {
        Probe p;
        WiFi.ip=IPAddress(0U);
        for (unsigned i=0;i<60;i++) p.retryStation(100+20000UL*i);
        assert(WiFi.begins==60 && !WiFi.cycles);
        p.updating=true;
        WiFi.ip=IPAddress(192,168,1,20);
        p.retryStation(1300000);
        assert(WiFi.begins==60 && !WiFi.cycles);
        p.updating=false;
        WiFi.connected=WL_CONNECTED;
        p.retryStation(1300100);
        WiFi.connected=7;
        p.retryStation(1300200);
        assert(WiFi.begins==61 && !WiFi.cycles);
        p.wifiModeRunning=WIFIMODE_AP;
        p.retryStation(1400000);
        assert(WiFi.begins==61 && !WiFi.cycles);
    }
    WiFi=Wifi{};
 {Probe lease;
  assert(lease.configureStation()&&WiFi.configArguments==0);
  lease.staticIp=true;assert(lease.configureStation()&&WiFi.configArguments==3);
  lease.dns1="192.168.4.1";assert(lease.configureStation()&&WiFi.configArguments==4);
  lease.dns2="192.168.4.2";assert(lease.configureStation()&&WiFi.configArguments==5);
  lease.dns1="";assert(lease.configureStation()&&WiFi.configArguments==4);
  lease.dns1="0.0.0.0";assert(lease.configureStation()&&WiFi.configArguments==4);
  lease.dns2="0.0.0.0";assert(lease.configureStation()&&WiFi.configArguments==3);
  lease.gateway="invalid";assert(lease.configureStation()&&WiFi.configArguments==0);
  WiFi.configOk=false;assert(!lease.configureStation());WiFi.configOk=true;
  WiFi.connected=WL_CONNECTED;lease.serviceWifiStatus();
  for(unsigned i=0;i<1000;++i){lease.addressPending=true;lease.serviceWifiStatus();}
  assert(lease.mdns==1&&lease.notifications==1&&!lease.losses);
  lease.addressPending=true;lease.updating=true;WiFi.ip=IPAddress(192,168,1,55);
  lease.serviceWifiStatus();assert(lease.addressPending&&lease.mdns==1);
  lease.updating=false;lease.serviceWifiStatus();lease.serviceWifiStatus();
  assert(lease.mdns==2&&lease.notifications==2&&lease.stationAddress==WiFi.ip);
#ifndef MINIMAL
  assert(lease.losses==1);
#endif
  WiFi.connected=0;lease.serviceWifiStatus();
  assert(!lease.stationAddress&&lease.notifications==3);
  WiFi.ip=IPAddress(192,168,1,20);}
 Probe p;p.wifiOfflineSince=5000;
    p.updateWifiRecovery(124999);assert(!p.recoveryApActive);
    p.updating=true;p.updateWifiRecovery(125000);assert(!p.recoveryApActive);
    p.updating=false;p.updateWifiRecovery(125000);
    assert(p.recoveryApActive&&p.wifiModeDesired==WIFIMODE_STATION&&WiFi.modeValue==WIFI_AP_STA&&WiFi.disconnects==0&&p.dnsApServer);
    auto* originalDns=p.dnsApServer;p.startApDns();assert(p.dnsApServer==originalDns);
    for(int i=0;i<5;++i){p.connectWifi();assert(WiFi.selectedLock&&!memcmp(WiFi.selected,p.bssid,6));}
    const unsigned long end=125000+maxApRunTimeMinutes*60000UL;
    p.updating=true;p.updateWifiRecovery(end+1);assert(p.recoveryApActive);
    p.updating=false;p.updateWifiRecovery(end+1);assert(!p.recoveryApActive&&!p.dnsApServer);
    p.updateWifiRecovery(end+120000);assert(!p.recoveryApActive);
    p.updateWifiRecovery(end+120001);assert(p.recoveryApActive);
    p.wifiModeDesired=WIFIMODE_AP;p.transition(end+120001);
    assert(!p.recoveryApActive&&p.wifiModeRunning==WIFIMODE_AP&&WiFi.modeValue==WIFI_AP);
    p.wifiModeDesired=WIFIMODE_STATION;p.transition(end+120002);
    assert(!p.dnsApServer&&p.wifiOfflineSince==end+120002);
    {Probe healthy;healthy.bssidLocked=false;healthy.fallback=true;WiFi.connected=WL_CONNECTED;
     healthy.updateWifiRecovery(1000000);assert(!healthy.recoveryApActive);
     healthy.staticIp=true;healthy.gatewayLastSeen=1000000;cachedGateway=true;
     healthy.updateWifiRecovery(1500000);assert(!healthy.recoveryApActive&&arpRequests);
     cachedGateway=false;healthy.updateWifiRecovery(1619999);assert(!healthy.recoveryApActive);
     healthy.updateWifiRecovery(1625000);assert(healthy.recoveryApActive);
     // Returning to the LAN does not cut off a user who is editing recovery settings.
     cachedGateway=true;healthy.updateWifiRecovery(1630000);assert(healthy.recoveryApActive);}
    WiFi.connected=0;
    {Probe wrap;wrap.wifiOfflineSince=ULONG_MAX-60000UL;
     wrap.updateWifiRecovery(wrap.wifiOfflineSince+119999UL);assert(!wrap.recoveryApActive);
     wrap.updateWifiRecovery(wrap.wifiOfflineSince+120000UL);assert(wrap.recoveryApActive);}
    {Probe disabled;disabled.bssidLocked=false;disabled.fallback=false;disabled.updateWifiRecovery(3000000);
#ifdef MINIMAL
     assert(disabled.recoveryApActive);
#else
     assert(!disabled.recoveryApActive);
#endif
    }
    {Probe local;testMillis=100;local.startLocalRecovery();local.transition(100);
     assert(local.localRecoveryActive&&local.wifiModeRunning==WIFIMODE_AP);
     local.updateWifiRecovery(300099);assert(local.localRecoveryActive);
     local.updateWifiRecovery(300100);assert(!local.localRecoveryActive&&local.wifiModeDesired==WIFIMODE_STATION);}
    {Probe collision;collision.staticIp=true;WiFi.ip=IPAddress(0U);collision.startRecoveryAp(0);assert(WiFi.apIp==IPAddress(172,31,255,1));}
    {Probe failed;WiFi.apOk=false;unsigned attempts=WiFi.aps;
     failed.updateWifiRecovery(120000);assert(WiFi.aps==attempts+1&&!failed.dnsApServer);
     failed.updateWifiRecovery(239999);assert(WiFi.aps==attempts+1);
     WiFi.apOk=true;failed.updateWifiRecovery(240000);assert(failed.recoveryApActive);}
    {Probe boot;boot.wifiModeDesired=WIFIMODE_AP;WiFi.apOk=false;unsigned attempts=WiFi.aps;
     boot.transition(5);assert(boot.configApRetryPending&&!boot.dnsApServer);
     boot.transition(20004);assert(WiFi.aps==attempts+1);
     WiFi.apOk=true;boot.transition(20005);assert(boot.dnsApServer&&!boot.configApRetryPending);}
    puts("PASS fault-only AP+STA, gateway ARP, offline timeout, physical recovery expiry, BSSID retries, OTA deferral and clock wrap");
}
'''
        for define, suffix in [('', 'normal'), ('#define MINIMAL\n', 'minimal'), ('#define DEBUG\n', 'debug')]:
            self.compile_run(define+source, 'medium_recovery_'+suffix)


if __name__ == '__main__':
    unittest.main()
