function enhanceHome(home) {
    const target = home.querySelector('#target');
    if (target) {
        const apply = home.querySelector('[value="targetTemperature"]');
        const confirmed = Number(target.defaultValue);
        const dial = home.querySelector('.dial');
        const effect = document.createElement('small');
        effect.id = 'effect';
        effect.setAttribute('role','status');
        target.setAttribute('aria-describedby',effect.id);
        const discard = document.createElement('button');
        discard.type = 'button';
        discard.textContent = 'Discard draft';
        discard.onclick = () => { target.value = target.defaultValue; target.oninput(); target.focus(); };
        apply.parentElement.after(effect,discard);
        const resume = home.querySelector('[value=switchBackToAuto]')?.getAttribute('aria-checked') === 'true';
        const program = home.querySelector('.program');
        const when = program?.dataset.when;
        const hint = program?.hasAttribute('data-off') ? 'Stored target · device off' : !resume ? 'Manual hold' : when ? 'Resume ' + when : 'Until the next period';
        function changed() {
            discard.hidden = apply.disabled = target.valueAsNumber === confirmed;
            const ready = !apply.disabled && target.validity.valid;
            apply.textContent = ready ? 'Set ' + target.valueAsNumber + ' °C' : 'Set target';
            effect.hidden = !ready;
            effect.textContent = ready ? hint : '';
        }
        // Partial numbers are normal while typing. Report errors on blur or submit.
        target.onblur = target.oninvalid = () => {
            if (!target.validity.valid) {
                effect.hidden = false;
                effect.textContent = target.validationMessage;
            }
        };
        const syncDial = installDial(dial, target, apply, changed);
        target.oninput = () => { changed(); syncDial(); };
        changed();
        for (const [label, sign] of [['Decrease', -1], ['Increase', 1]]) {
            const button = document.createElement('button');
            button.type = 'button';
            button.textContent = sign < 0 ? '−' : '+';
            button.setAttribute('aria-label', label + ' setpoint');
            button.onclick = () => { if (sign < 0) target.stepDown(); else target.stepUp(); target.oninput(); };
            if (sign < 0) target.before(button);
            else target.after(button);
        }
    }
    if (HTMLFormElement.prototype.requestSubmit) {
        for (const row of home.querySelectorAll('.choice')) {
            const select = row.querySelector('select'), apply = row.querySelector('button');
            const group = document.createElement('div');
            group.className = 'segments';
            group.setAttribute('role', 'group');
            group.setAttribute('aria-label', select.parentNode.firstChild.textContent);
            for (const option of select.options) {
                const button = document.createElement('button');
                button.type = 'button';
                button.textContent = option.text;
                button.setAttribute('aria-pressed', String(option.selected));
                button.onclick = () => {
                    if (option.selected) return;
                    select.value = option.value;
                    select.form.requestSubmit(apply);
                };
                group.append(button);
            }
            select.hidden = apply.hidden = true;
            row.append(group);
        }
    }
}

const home = document.querySelector('.dashboard');
if (home) {
    let current = home, readAt = Date.now(), busy = false, notice = '', failed = false;
    let draft = null, needsRead = false;
    const token = root => root.querySelector('[name=csrf]')?.value;
    function remember() {
        const target = current.querySelector('#target');
        // A refresh is not an edit. Preserve the baseline across repeated reads.
        if (target) {
            if (target.valueAsNumber === Number(target.defaultValue)) draft = null;
            else if (target.value !== draft?.value)
                draft = {value:target.value, base:target.defaultValue, boot:token(current)};
        }
        try {
            if (draft) sessionStorage.setItem('home-draft',JSON.stringify(draft));
            else sessionStorage.removeItem('home-draft');
        } catch {}
    }
    function restore() {
        const target = current.querySelector('#target');
        if (!draft) return;
        if (draft.boot !== token(current)) {
            if (token(current)) {
                if (target) { target.value = target.defaultValue; target.oninput(); }
                draft = null;
                remember();
                notice = 'Device restarted · review the target';
            }
        } else if (target) {
            // A lost POST response can still have changed the thermostat.
            if (Number(draft.value) === Number(target.defaultValue)) { remember(); return; }
            target.value = draft.value;
            target.oninput();
            if (draft.base !== target.defaultValue) notice = 'Device target ' + target.defaultValue + ' °C · review draft';
        } else notice = 'Draft kept while target is unavailable';
    }
    function age() {
        const minutes = Math.max(0, Math.floor((Date.now() - readAt) / 60000));
        const elapsed = minutes ? minutes + ' min ago' : 'just now';
        current.querySelector('.fresh span').textContent = failed ? notice + ' · read ' + elapsed :
            notice ? notice + (minutes ? ' · read ' + elapsed : '') : (current.querySelector('.reading') ? 'Updated ' + elapsed : '');
        current.querySelector('.fresh a').textContent = failed ? 'Check state' : 'Refresh';
        current.querySelector('.fresh').classList.toggle('failed',failed);
    }
    async function update(button, focus, background = false) {
        if (busy || (button && needsRead)) return;
        busy = true;
        const old = current;
        const key = button?.value;
        const form = old.querySelector('form');
        const controller = new AbortController();
        const timer = setTimeout(() => controller.abort(), 8000);
        let rejected = false;
        try {
            remember();
            const opts = {cache:'no-store',signal:controller.signal};
            if (key) {
                opts.method = 'POST';
                opts.body = new URLSearchParams({csrf:token(old), apply:key, [key]:form.elements.namedItem(key).value});
            }
            // Prevent edits being lost while a snapshot is in flight.
            if (form) form.inert = true;
            old.querySelector('.fresh span').textContent = key ? 'Sending…' : 'Refreshing…';
            let response = await fetch(key ? '/save_control?controls' : '/config?controls',opts);
            rejected = [400,401,403,409].includes(response.status);
            // Acceptance is not confirmation. At most two GETs, never retry a
            // POST, including after a broken connection or lost response.
            let fresh;
            for (const delay of [220, 1650, 0]) {
                if (!response.ok) throw Error();
                if (response.status !== 202) {
                    const doc = new DOMParser().parseFromString(await response.text(),'text/html');
                    fresh = doc.querySelector('.dashboard');
                    if (!fresh || doc.title !== document.title) throw Error();
                    if (!fresh.querySelector('[data-pending]')) break;
                }
                if (!delay) throw Error();
                old.querySelector('.fresh span').textContent = 'Checking controller…';
                await new Promise(resolve => { setTimeout(resolve,delay); });
                response = await fetch('/config?controls',{cache:'no-store',signal:controller.signal});
            }
            const newToken = token(fresh), toolsToken = document.querySelector('.tools [name=csrf]');
            if (newToken && toolsToken && newToken !== toolsToken.value) { location.replace('/config'); return; }
            let result = '';
            if (key) {
                const expected = form.elements.namedItem(key).value;
                const observed = fresh.querySelector('button[value="'+key+'"]')?.getAttribute('aria-checked')
                    ?? fresh.querySelector('[name="'+key+'"]')?.value;
                const matches = key === 'targetTemperature' ? Number(expected) === Number(observed) : expected === observed;
                if (matches && key === 'targetTemperature') draft = null;
                result = matches ? 'Confirmed' : 'Device state differs · check controls';
                if (!newToken) throw Error();
            }
            current.replaceWith(fresh);
            current = fresh;
            enhanceHome(current);
            needsRead = false;
            failed = false;
            notice = result;
            readAt = Date.now();
            restore();
            if (!draft) remember();
            if (focus) {
                const next = focus === '.segments' ? current.querySelector('select[name="' + key + '"]')
                    ?.closest('.choice').querySelector('[aria-pressed=true]') : current.querySelector(focus);
                (next || current.querySelector('.fresh a')).focus({preventScroll:true});
            }
            else if (!background) current.querySelector('.fresh a').focus();
        } catch {
            failed = true;
            if (key) needsRead = true;
            notice = key ? (rejected ? 'Request rejected' : 'Outcome unknown') : 'Refresh failed';
            if (key && form) {
                for (const select of form.querySelectorAll('select')) {
                    const chosen = Array.from(select.options).find(option => option.defaultSelected);
                    if (chosen) select.value = chosen.value;
                }
            }
        } finally {
            if (form) form.inert = needsRead;
            if (needsRead && !background) current.querySelector('.fresh a').focus();
            busy = false;
            clearTimeout(timer);
            age();
        }
    }
    const root = home.parentNode;
    root.addEventListener('submit', event => {
        if (event.defaultPrevented || !current.contains(event.target) || !event.submitter) return;
        event.preventDefault();
        const key = event.submitter.value;
        const active = document.activeElement;
        const focus = active.matches('.dial-range') ? '.dial-range' :
            active.closest('.segments') ? '.segments' :
            key === 'targetTemperature' ? '#target' : 'button[value="' + key + '"]';
        update(event.submitter,focus);
    });
    root.addEventListener('click', event => {
        if (event.defaultPrevented || !event.target.closest('.fresh a') || event.ctrlKey || event.metaKey || event.shiftKey) return;
        event.preventDefault();
        update();
    });
    enhanceHome(home);
    try { draft = JSON.parse(sessionStorage.getItem('home-draft')); } catch {}
    restore();
    age();
    if (home.querySelector('[data-pending]')) update(null,null,true);
    window.addEventListener('pagehide',remember);
    document.addEventListener('visibilitychange',() => {
        if (!document.hidden && Date.now() - readAt > 60000) update(null,null,true);
    });
    setInterval(() => { if (!document.hidden && !busy) age(); },60000);
}
