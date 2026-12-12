import json
from pathlib import Path
import shutil
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which("node"), "Node.js is needed to test embedded JavaScript")
class PasswordUiTests(unittest.TestCase):
    def test_keep_password_readonly(self):
        script = "\n".join((ROOT / "ui" / file).read_text() for file in ("common.js", "admin.js"))
        probe = r'''
const vm = require('node:vm'), assert = require('node:assert/strict');
for (const saved of [true, false]) {
    const wifi = new EventTarget(), mqtt = new EventTarget();
    wifi.checked = saved;
    mqtt.checked = !saved;
    const form = {elements:{keepWifiPassword:wifi, keepMqttPassword:mqtt}};
    const nodes = {p:{form,value:'wifi draft'}, mp:{form,value:'mqtt draft'}, mqtt:{}, staticIpEnabled:{checked:false},
        staticIpGroup:{style:{}}, mqttEnabled:{checked:saved}, mqttGroup:{style:{}}};
    const document = {addEventListener(){}, getElementById(id){return nodes[id];}};
    vm.runInNewContext(SOURCE, {document, location:{pathname:'/wifi', hash:'#mqtt'}});
    assert.equal(nodes.mqtt.open, true);
    assert.equal(nodes.staticIpGroup.style.display, 'none');
    assert.equal(nodes.mqttGroup.style.display, saved ? 'block' : 'none');
    function check() {
        assert.equal(nodes.p.readOnly, wifi.checked);
        assert.equal(nodes.mp.readOnly, mqtt.checked);
        // Disabled fields would disappear from the POST expected by handleHttpSave.
        assert.ok(!nodes.p.disabled && !nodes.mp.disabled);
        if (wifi.checked) assert.equal(nodes.p.value, '');
        if (mqtt.checked) assert.equal(nodes.mp.value, '');
    }
    check();
    assert.equal(saved ? nodes.mp.value : nodes.p.value, saved ? 'mqtt draft' : 'wifi draft');
    for (const keep of [wifi, mqtt, wifi, mqtt]) {
        const [input, other] = keep === wifi ? [nodes.p, nodes.mp] : [nodes.mp, nodes.p];
        const untouched = other.value;
        if (!keep.checked) input.value = 'new draft';
        keep.checked = !keep.checked;
        keep.dispatchEvent(new Event('change'));
        assert.equal(other.value, untouched);
        check();
    }
}
'''
        subprocess.run(["node", "-e", "const SOURCE=" + json.dumps(script) + ";\n" + probe], check=True)


@unittest.skipUnless(shutil.which("node"), "Node.js is needed to test embedded JavaScript")
class WebUiTests(unittest.TestCase):
    def test_password_toggle_and_upload_feedback(self):
        script = (ROOT / "ui/common.js").read_text()
        probe = r'''
const vm = require('node:vm'), assert = require('node:assert/strict');
const nodes={password:{type:'password'},upload:{disabled:false,textContent:'Upload'}};
const scope={document:{getElementById(id){return nodes[id];}}};
vm.runInNewContext(SOURCE,scope);
scope.sp('password');assert.equal(nodes.password.type,'text');
scope.sp('password');assert.equal(nodes.password.type,'password');
scope.disableBtn('upload');assert.equal(nodes.upload.disabled,true);
assert.equal(nodes.upload.textContent,'Uploading firmware...');
scope.disableBtn('missing');
'''
        subprocess.run(["node", "-e", "const SOURCE=" + json.dumps(script) + ";\n" + probe], check=True)

    def test_web_log_has_one_ping_timer_and_bounded_text(self):
        script = (ROOT / "ui/weblog.js").read_text()
        probe = r'''
const vm=require('node:vm'),assert=require('node:assert/strict');
const text={value:'',scrollTop:0},intervals=new Map(),timeouts=[];
let next=0;
class Socket{constructor(){this.readyState=1;}send(){} }
const scope={location:{host:'thermostat'},document:{getElementById(){return text;}},eb(){return text;},WebSocket:Socket,
setInterval(fn){intervals.set(++next,fn);return next;},clearInterval(id){intervals.delete(id);},
setTimeout(fn){timeouts.push(fn);return next++;},clearTimeout(){}};
vm.runInNewContext(SOURCE,scope);scope.ws.onopen();assert.equal(intervals.size,1);
for(let i=0;i<20;i++)scope.ping();assert.equal(timeouts.length,0);
scope.ws.onmessage({data:'x'.repeat(100000)});assert.equal(text.value.length,65536);
scope.ws.onclose({reason:'test'});assert.equal(intervals.size,0);assert.equal(timeouts.length,1);
'''
        subprocess.run(["node", "-e", "const SOURCE=" + json.dumps(script) + ";\n" + probe], check=True)

    def test_checkbox_groups_have_distinct_branches(self):
        script = (ROOT / "ui/common.js").read_text()
        probe = r'''
const vm=require('node:vm'),assert=require('node:assert/strict');
const nodes={staticIpEnabled:{checked:false},staticIpGroup:{style:{}},mqttEnabled:{checked:false},mqttGroup:{style:{}}};
const scope={document:{addEventListener(){},getElementById(id){return nodes[id];}}};
vm.runInNewContext(SOURCE,scope);
for(const enabled of [false,true]){
    nodes.staticIpEnabled.checked=enabled;nodes.mqttEnabled.checked=enabled;
    scope.hideStaticIpGroup();scope.hideMqttGroup();
    assert.equal(nodes.staticIpGroup.style.display,enabled?'block':'none');
    assert.equal(nodes.mqttGroup.style.display,enabled?'block':'none');
}
'''
        subprocess.run(["node", "-e", "const SOURCE=" + json.dumps(script) + ";\n" + probe], check=True)
