"""Exercise the controls rendered by the firmware without sending device commands."""
from pathlib import Path
import json
import re
import shutil
import subprocess
import tempfile
import unittest

from render_ui import ROOT, render_pages


class DashboardTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("google-chrome-stable") or shutil.which("chromium"), "Chromium unavailable")
    def test_setpoint_and_each_mode_submit_only_the_selected_command(self):
        pages = render_pages()
        self.assertIn('>Manual</option>', pages['/config'])
        self.assertNotIn('>Manual</option>', pages['/home-bac'])
        self.assertNotIn("class='tools'", pages['/controls-preview'])
        self.assertIn("action='/save_control'", pages['/controls-preview'])
        page = re.sub(r'<script[^>]*src=[^>]+></script>|<link[^>]*>', '', pages["/home-bac"])
        self.assertIn("Target managed by ECO", pages["/home-eco"])
        self.assertNotIn("class='confirmed'>Target managed by ECO", page)
        fixtures = {key: re.search(r"<section class='dashboard'>.*?</form>.*?</a></section>", pages[key], re.S)[0]
                    for key in ("/home-bac", "/home-eco")}
        setup = "const fixtures = " + json.dumps(fixtures) + ";"

        script = (ROOT / 'ui/dial.js').read_text() + (ROOT / 'ui/home.js').read_text()
        checks = """
const form = document.querySelector('.dashboard form');
let command, value, posts = 0;
form.addEventListener('submit', event => {
    event.preventDefault();
    posts++;
    command = event.submitter.value;
    value = new FormData(form).get(command);
});
function assert(ok) { if (!ok) throw new Error('control mismatch'); }
const input = form.elements.targetTemperature, start = input.valueAsNumber;
assert(form.querySelector('[value="targetTemperature"]').disabled);
form.querySelector('[aria-label="Increase setpoint"]').click();
assert(input.valueAsNumber === start + Number(input.step) && posts === 0);
form.querySelector('[value="targetTemperature"]').click();
assert(command === 'targetTemperature' && Number(value) === input.valueAsNumber);
form.querySelector('[aria-label="Decrease setpoint"]').click();
assert(input.valueAsNumber === start && posts === 1 && form.querySelector('[value="targetTemperature"]').disabled);
input.value = ''; // An unrelated empty setpoint must not block a mode or fan change.
form.querySelector('button[value="locked"]').click();
assert(command === 'locked' && value === 'false');
const groups = form.querySelectorAll('.segments');
assert(groups.length === 3);
for (const group of groups) {
    const before = posts;
    group.querySelector('[aria-pressed=true]').click();
    assert(posts === before);
    const button = group.querySelector('[aria-pressed=false]');
    if (!button) continue;
    const previous = posts;
    button.click();
    const select = group.closest('.choice').querySelector('select');
    assert(posts === previous + 1 && command === select.name && value === select.value);
    assert(group.getAttribute('aria-label') && select.selectedOptions[0].text === button.textContent);
}
(async () => {
    input.value = '21.5';
    input.dispatchEvent(new Event('input'));
    const snapshot = key => '<title>' + document.title + '</title>' + fixtures[key];
    let response;
    window.fetch = async () => ({ok:true, text:async () => response});
    async function refresh(key) {
        response = snapshot(key);
        document.querySelector('.fresh a').click();
        await new Promise(resolve => {
            const observer = new MutationObserver(() => {
                if (document.activeElement.matches('.fresh a')) { observer.disconnect(); resolve(); }
            });
            observer.observe(document.querySelector('main'), {childList:true, subtree:true});
        });
    }
    await refresh('/home-eco');
    assert(!document.querySelector('#target') && !document.querySelector('.dial-range') && document.querySelector('.confirmed').textContent.includes('ECO'));
    await refresh('/home-bac');
    assert(document.querySelector('#target').value === '21.5' && !document.querySelector('[value="targetTemperature"]').disabled);
    const requests = [];
    let loseResponse = false;
    window.fetch = async (url, opts) => {
        requests.push({url, fields:opts.body && Object.fromEntries(opts.body)});
        if (loseResponse) throw new Error('Connection interrupted');
        return {ok:true, text:async () => snapshot('/home-bac')};
    };
    const settle = () => new Promise(resolve => queueMicrotask(() => queueMicrotask(resolve)));
    let lock = document.querySelector('button[value=locked]');
    assert(lock.matches('[role=switch][aria-checked=true]'));
    lock.click();
    await settle();
    assert(requests.length === 1 && requests[0].fields.apply === 'locked' &&
        Object.keys(requests[0].fields).sort().join() === 'apply,csrf,locked');
    assert(document.querySelector('#target').value === '21.5' && document.activeElement.value === 'locked');
    loseResponse = true;
    document.querySelector('button[value=targetTemperature]').click();
    await settle();
    assert(document.querySelector('.fresh').textContent.includes('Outcome unknown'));
    const pending = document.querySelector('.dashboard form');
    const retry = pending.querySelector('button[value=targetTemperature]');
    pending.requestSubmit(retry);
    await settle();
    assert(pending.inert && requests.length === 2);
    document.querySelector('.fresh a').click();
    await settle();
    assert(pending.inert && requests.length === 3 && !requests[2].fields);
    loseResponse = false;
    document.querySelector('.fresh a').click();
    await settle();
    assert(requests.length === 4 && !requests[3].fields && document.querySelector('#target').value === '21.5');
    assert(!document.querySelector('.dashboard form').inert);
    // A changed device target must stay visible through repeated reads of the
    // same draft. If the lost POST actually succeeded, drop the stale draft.
    const target = () => document.querySelector('#target');
    const read = async value => {
        window.fetch = async () => ({ok:true, text:async () =>
            snapshot('/home-bac').replace("value='20.0' required","value='" + value + "' required")});
        document.querySelector('.fresh a').click();
        await settle();
    };
    for (let i=0; i<2; ++i) {
        await read('19.0');
        assert(target().value === '21.5' && document.querySelector('.fresh').textContent.includes('review draft'));
    }
    await read('21.5');
    assert(!document.querySelector('.fresh').textContent.includes('review draft'));
    await read('18.0');
    assert(target().value === '18.0');
    // Formatting-only edits (18 vs 18.0) must not resurrect on a later read.
    target().value = '18';
    target().oninput();
    await read('20.0');
    assert(target().value === '20.0');
    target().value = '20.3';
    target().oninput();
    const hint = document.getElementById(target().getAttribute('aria-describedby'));
    assert(hint.hidden);
    target().onblur();
    assert(!hint.hidden && hint.textContent === target().validationMessage && hint.textContent.length);
    document.querySelector('[value=targetTemperature]').click();
    assert(!target().validity.valid && document.activeElement === target());
    window.fetch = async () => ({ok:false,status:409});
    document.querySelector('button[value=locked]').click();
    await settle();
    assert(target().form.inert && document.querySelector('.fresh').textContent.includes('Request rejected'));
    await read('20.0');
    assert(!target().form.inert && target().value === '20.3');
    document.body.dataset.result = 'passed';
})();
"""
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'dashboard.html'
            path.write_text(page.replace('</body>', '<script>'+setup+script+checks+'</script></body>'))
            browser = shutil.which("google-chrome-stable") or shutil.which("chromium")
            result = subprocess.run([browser, '--headless', '--disable-gpu', '--disable-background-networking',
                                     '--no-first-run', '--user-data-dir='+tmp+'/profile', '--dump-dom', path.as_uri()],
                                    capture_output=True, text=True, timeout=30, check=True)
            self.assertIn('data-result="passed"', result.stdout)
