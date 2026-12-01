function enhanceHome(home) {
    const target = home.querySelector('#target');
    if (target) {
        const apply = home.querySelector('[value="targetTemperature"]');
        const confirmed = Number(target.defaultValue);
        const dial = home.querySelector('.dial');
        function changed() {
            apply.disabled = !target.validity.valid || target.valueAsNumber === confirmed;
            apply.textContent = apply.disabled ? 'Set target' : 'Set ' + target.valueAsNumber + ' °C';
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
    let current = home, readAt = Date.now(), busy = false, draft = null;
    function age() {
        if (current.querySelector('.fresh').classList.contains('failed')) return;
        const minutes = Math.max(0, Math.floor((Date.now() - readAt) / 60000));
        current.querySelector('.fresh span').textContent = current.querySelector('.reading')
            ? (minutes ? 'Updated ' + minutes + ' min ago' : 'Updated just now') : '';
    }
    async function refresh(event) {
        if (!event.target.closest('.fresh a') || event.ctrlKey || event.metaKey || event.shiftKey) return;
        event.preventDefault();
        if (busy) return;
        busy = true;
        const text = current.querySelector('.fresh span');
        text.textContent = 'Refreshing…';
        const controller = new AbortController();
        const timer = setTimeout(() => controller.abort(), 8000);
        try {
            const response = await fetch('/config?controls', {cache:'no-store', signal:controller.signal});
            if (!response.ok) throw Error();
            const doc = new DOMParser().parseFromString(await response.text(), 'text/html');
            const fresh = doc.querySelector('.dashboard');
            if (!fresh || doc.title !== document.title) throw Error();
            const token = fresh.querySelector('[name=csrf]'), toolsToken = document.querySelector('.tools [name=csrf]');
            if (token && toolsToken && token.value !== toolsToken.value) { location.replace('/config'); return; }
            const old = current.querySelector('#target'), next = fresh.querySelector('#target');
            if (old) draft = old.value === old.defaultValue ? null : old.value;
            if (next && draft !== null) next.value = draft;
            current.replaceWith(fresh);
            current = fresh;
            enhanceHome(current);
            readAt = Date.now();
            age();
            current.querySelector('.fresh a').focus();
        } catch {
            current.querySelector('.fresh').classList.add('failed');
            text.textContent = 'Refresh failed · retry';
        } finally {
            clearTimeout(timer);
            busy = false;
        }
    }
    enhanceHome(home);
    age();
    setInterval(() => { if (!document.hidden && !busy) age(); }, 60000);
    home.parentNode.addEventListener('click', refresh);
}
