"""Run the progressive enhancement against the rendered form in a real browser."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

from render_ui import ROOT, render_pages


class ProgramPreviewTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("google-chrome-stable") or shutil.which("chromium"), "Chromium unavailable")
    def test_preview_midnight_copy_and_invalid_input(self):
        page = render_pages()["/thermostat_schedules"]
        page = re.sub(r'<script[^>]*src=[^>]+></script>|<link[^>]*>', '', page)
        # Fixture deliberately uses equal times and end-of-day midnight.
        setup = """
const grid = document.querySelector('.schedules'), form = grid.closest('form');
function setGroup(group, temps) {
    ['06:00','06:00','09:00','12:00','18:00','00:00'].forEach((time,i) => {
        form.elements[group+(i+1)+'h'].value=time;
        form.elements[group+(i+1)+'t'].value=temps[i];
    });
}
setGroup('w',[18,19,20,21,22,23]);setGroup('a',[14,15,16,17,18,19]);setGroup('u',[8,9,10,11,12,13]);
grid.dataset.day=5;grid.dataset.minute=1439;
"""
        checks = """
const panel=document.querySelector('section'), select=panel.querySelector('select');
const status=()=>panel.querySelector('.next').textContent + form.querySelector('[role=status]').textContent;
function assert(ok){if(!ok)throw new Error('preview assertion failed');}
function day(d){select.value=d;select.dispatchEvent(new Event('change'));}
function input(){form.dispatchEvent(new Event('input'));}
function first(){return panel.querySelector('li').textContent;}
assert(panel.querySelector('summary').textContent.includes('Fri 23:59 · 22 °C'));
assert(panel.querySelector('.timeline span').dataset.temp === '23°');
day(6);assert(first().includes('00:00–06:00 · 23'));assert(status().includes('Sat 00:00 · 23'));
assert(panel.querySelector('summary').textContent === 'Day profile');
day(0);assert(first().includes('00:00–06:00 · 19') && grid.children[0].hidden && !grid.children[2].hidden);
day(1);assert(first().includes('00:00–06:00 · 13'));
form.elements.a1h.value='00:00';form.elements.a2h.value='00:00';input();
assert(status().includes('Sat 00:00 · 15'));
let posts=0;form.onsubmit=e=>{e.preventDefault();posts++;};
const copy=grid.children[0].querySelector('.copy-tools button'), destination=copy.nextElementSibling;
destination.value='1';copy.click();
assert(posts===0 && form.elements.u6t.value==='13' && form.elements.a2h.value==='06:00');
form.querySelector('.schedule-save').querySelectorAll('button')[1].click();
assert(form.elements.a1t.value==='14');
destination.value='both';copy.click();
assert(posts===0 && form.elements.u6t.value==='23' && form.elements.a2h.value==='06:00');
assert(status().includes('Unsaved changes'));
form.elements.w3h.value='01:00';input();assert(!panel.querySelector('li') && status().includes('Period 3') && status().includes('06:00'));
assert(form.querySelector('button[type=submit]').disabled && new FormData(form).has('u6t'));
day(0);
form.querySelector('.schedule-save button[type=button]').click();
assert(document.activeElement===form.elements.w3h && !grid.children[0].hidden);
assert(form.elements.w3h.getAttribute('aria-invalid')==='true');
form.elements.w3h.value='09:00';input();
assert(!form.elements.w3h.hasAttribute('aria-invalid') && form.querySelector('.schedule-save button[type=button]').hidden);
document.body.dataset.result='passed';
"""
        script = (ROOT / 'ui/schedules.js').read_text()
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "preview.html"
            path.write_text(page.replace('</body>', '<script>'+setup+script+checks+'</script></body>'))
            browser = shutil.which("google-chrome-stable") or shutil.which("chromium")
            result = subprocess.run([browser, '--headless', '--disable-gpu', '--disable-background-networking',
                                     '--no-first-run', '--user-data-dir='+tmp+'/profile', '--dump-dom', path.as_uri()],
                                    capture_output=True, text=True, timeout=30, check=True)
            self.assertIn('data-result="passed"', result.stdout)
