"""Run pointer and accessibility regressions on the native browser range control."""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from render_ui import ROOT, render_pages


class DialTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("google-chrome-stable") or shutil.which("chromium"), "Chromium unavailable")
    def test_release_cancel_capture_limits_and_step(self):
        pages = render_pages()
        scripts = (ROOT / 'ui/dial.js').read_text() + (ROOT / 'ui/home.js').read_text()
        checks = """
for (const [minimum,step] of [[5,.5],[10,.5],[5,.1],[5,1]]) {
    document.body.innerHTML = fixture;
    const home = document.querySelector('.dashboard'), source = home.querySelector('#target');
    Object.assign(source,{min:String(minimum),step:String(step),defaultValue:"18"});
    enhanceHome(home);
    const range = home.querySelector('.dial-range'), dial = home.querySelector('.dial');
    const arc = dial.querySelector('path'), apply = home.querySelector('button[value="targetTemperature"]');
    if (getComputedStyle(dial.querySelector("svg")).touchAction !== "none") throw Error("arc gestures must not scroll");
    const posts = [];
    source.form.onsubmit = e => { e.preventDefault(); posts.push([e.submitter.value,source.valueAsNumber]); };
    dial.getBoundingClientRect = () => ({left:0,top:0,width:200,height:200});
    // Synthetic PointerEvents cannot acquire a browser pointer capture.
    arc.setPointerCapture = () => {};
    function fire(type,fraction,id=1,center=false) {
        const angle=(135+270*fraction)*Math.PI/180;
        arc.dispatchEvent(new PointerEvent(type,{pointerId:id,button:0,isPrimary:id===1,
            clientX:Math.round(100+(center?0:86*Math.cos(angle))),clientY:Math.round(100+(center?0:86*Math.sin(angle)))}));
    }
    function assert(ok){if(!ok)throw Error('dial regression: '+minimum+'/'+step);}
    assert([...dial.querySelectorAll('svg text')].map(e=>e.textContent).join()===minimum+',35');
    const initial=source.value, midway=minimum+(35-minimum)/2;
    const digits=dial.querySelector('strong').firstChild;
    const measured=digits.data;
    fire('pointerdown',0); fire('pointermove',.5);
    assert(posts.length===0 && source.value===initial);
    assert(digits.data===range.value && dial.classList.contains('editing'));
    assert(dial.querySelector('.confirmed').textContent==='Current '+measured+' °C');
    assert(range.valueAsNumber>=midway-step && range.valueAsNumber<=midway+step);
    fire('pointerup',0,2); assert(!posts.length);
    fire('pointerup',1);
    assert(posts.length===1 && posts[0][0]==='targetTemperature' && posts[0][1]===35);
    fire('pointerup',1); fire('lostpointercapture',1); assert(posts.length===1);
    for(const cancel of ['pointercancel','lostpointercapture','center']) {
        fire('pointerdown',.5);
        if(cancel==='center') fire('pointerup',.5,1,true); else fire(cancel,.5);
        fire('pointerup',.5);
        assert(posts.length===1 && source.valueAsNumber===35 && range.valueAsNumber===35);
    }
    for(const [x,y] of [[98,186],[102,186],[100,245],[100,-80]]) {
        fire('pointerdown',.5);
        arc.dispatchEvent(new PointerEvent('pointerup',{pointerId:1,isPrimary:true,clientX:x,clientY:y}));
        assert(posts.length===1 && source.valueAsNumber===35 && range.valueAsNumber===35);
    }
    fire('pointerdown',1); fire('pointerup',0); assert(posts[1][1]===minimum);
    fire('pointerdown',.5); fire('pointerup',.5);
    assert(source.validity.valid && Math.abs(posts[2][1]-midway)<=step/2+.001);
    source.value=initial;source.oninput();
    range.dispatchEvent(new KeyboardEvent('keydown',{key:'ArrowUp'}));
    range.stepUp();range.dispatchEvent(new Event('input'));range.dispatchEvent(new Event('change'));
    assert(posts.length===3);
    range.dispatchEvent(new KeyboardEvent('keyup',{key:'ArrowUp'}));
    assert(posts.length===4 && posts[3][1]===Number(initial)+step);
    source.value=initial;source.oninput();assert(apply.disabled);
    assert(digits.data===measured && !dial.classList.contains('editing'));
}
document.body.dataset.result='passed';
"""
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'dial.html'
            # The fixture contains no external script. The page renders each active range in turn.
            start = pages["/config"].index("<section class='dashboard'>")
            end = pages["/config"].index("<details class='tools'>", start)
            fixture = json.dumps(pages["/config"][start:end])
            css = pages['/css'] + (ROOT / 'ui/home.css').read_text()
            path.write_text('<style>'+css+'</style><body><script>window.onerror=(msg,file,line,col,err)=>document.body.dataset.error=err.stack; const fixture='+fixture+';\n'+scripts+checks+'</script></body>')
            browser = shutil.which("google-chrome-stable") or shutil.which("chromium")
            result = subprocess.run([browser,'--headless','--disable-gpu','--disable-background-networking',
                                     '--no-first-run','--user-data-dir='+tmp+'/profile','--dump-dom',path.as_uri()],
                                    capture_output=True,text=True,timeout=30,check=True)
            self.assertIn('data-result="passed"',result.stdout)
