function enhanceHome(home) {
    const target = home.querySelector('#target');
    if (target) {
        const apply = home.querySelector('[value="targetTemperature"]');
        const confirmed = Number(target.defaultValue);
        const dial = home.querySelector('.dial');
        const effect = document.createElement('small');
        effect.className = 'effect';
        const discard = document.createElement('button');
        discard.type = 'button';
        discard.textContent = 'Discard draft';
        discard.onclick = () => { target.value = target.defaultValue; target.oninput(); target.focus(); };
        apply.parentElement.after(effect,discard);
        function changed() {
            apply.disabled = !target.validity.valid || target.valueAsNumber === confirmed;
            apply.textContent = apply.disabled ? 'Set target' : 'Set ' + target.valueAsNumber + ' °C';
            const resume = home.querySelector('[value=switchBackToAuto]')?.getAttribute('aria-checked') === 'true';
            const program = home.querySelector('.program');
            const when = program?.dataset.when;
            discard.hidden = target.value === target.defaultValue || target.valueAsNumber === confirmed;
            effect.hidden = apply.disabled;
            effect.textContent = program?.hasAttribute('data-off') ? 'Stored target · device off' : !resume ? 'Manual hold' : when ? 'Until ' + when : 'Until the next period';
        }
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
        if (target) draft = target.value !== target.defaultValue
            ? {value:target.value, base:target.defaultValue, boot:token(current)} : null;
        try {
            if (draft) sessionStorage.setItem('home-draft',JSON.stringify(draft));
            else sessionStorage.removeItem('home-draft');
        } catch {}
    }
    function restore() {
        const target = current.querySelector('#target');
        if (!draft) return;
        if (draft.boot !== token(current)) {
            if (token(current)) { draft = null; remember(); notice = 'Device restarted · review the target'; }
        } else if (target) {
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
            const response = await fetch(key ? '/save_control' : '/config?controls',opts);
            rejected = [400,401,403,409].includes(response.status);
            if (!response.ok) throw Error();
            const doc = new DOMParser().parseFromString(await response.text(),'text/html');
            const fresh = doc.querySelector('.dashboard');
            if (!fresh || doc.title !== document.title) throw Error();
            const newToken = token(fresh), toolsToken = document.querySelector('.tools [name=csrf]');
            if (newToken && toolsToken && newToken !== toolsToken.value) { location.replace('/config'); return; }
            if (key === 'targetTemperature') draft = null;
            current.replaceWith(fresh);
            current = fresh;
            enhanceHome(current);
            needsRead = false;
            failed = false;
            notice = key === 'targetTemperature' ? 'Requested ' + form.elements.targetTemperature.value + ' °C' : key ? 'Request accepted' : '';
            readAt = Date.now();
            restore();
            if (!draft) remember();
            if (focus) current.querySelector(focus)?.focus({preventScroll:true});
            else if (!background) current.querySelector('.fresh a').focus();
        } catch {
            failed = true;
            if (key && !rejected) needsRead = true;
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
            active.closest('.segments') ? '.choice:has(select[name="' + key + '"]) .segments [aria-pressed=true]' :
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
    window.addEventListener('pagehide',remember);
    document.addEventListener('visibilitychange',() => {
        if (!document.hidden && Date.now() - readAt > 60000) update(null,null,true);
    });
    setInterval(() => { if (!document.hidden && !busy) age(); },60000);
}
