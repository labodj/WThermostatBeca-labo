// Native range handles steps and keyboard; only the arc captures pointers.
function installDial(dial, target, apply, changed) {
    const range = document.createElement('input');
    range.type = 'range';
    range.className = 'dial-range';
    range.min = target.min;
    range.max = target.max;
    range.step = target.step;
    range.setAttribute('aria-label', 'Target temperature');
    const warning = target.form.querySelector('.manual');
    if (warning) {
        warning.id = 'dial-manual';
        range.setAttribute('aria-describedby', warning.id);
    }
    dial.append(range);
    dial.insertAdjacentHTML('beforeend', '<svg class="dial-ring" viewBox="0 0 100 100" aria-hidden="true">' +
        '<path d="M19.6 80.4a43 43 0 1 1 60.8 0"/><circle cx="50" cy="7" r="3.65"/>' +
        '<text x="16" y="91">' + Number(range.min) + '</text><text x="84" y="91">' + Number(range.max) + '</text></svg>');
    const path = dial.querySelector('path'), caption = dial.querySelector('.confirmed');
    const original = caption.textContent;
    const reading = dial.querySelector('.reading'), label = reading.firstElementChild;
    const digits = reading.querySelector('strong').firstChild;
    const measured = digits.data, restingLabel = label.textContent;
    const min = Number(range.min), span = Number(range.max) - min;
    dial.style.setProperty('--unit', 270 / span + 'deg');
    let pointer = null, bounds, key = false, shown, editing;

    function display(preview) {
        // Installer limits on the panel can exceed the editable remote
        // range. Do not depict its clamped endpoint as a confirmed target.
        const value = preview ? range.value : target.defaultValue;
        if (shown === value && editing === preview) return;
        if (shown !== value) {
            const within = Number(value) >= min && Number(value) <= min + span;
            dial.querySelector('circle').style.display = within ? '' : 'none';
            dial.style.setProperty('--mark', (Number(value) - min) * 270 / span + 'deg');
            range.setAttribute('aria-valuetext', value + ' °C');
            shown = value;
        }
        digits.data = preview ? value : measured;
        if (editing !== preview) {
            dial.classList.toggle('editing', preview);
            label.textContent = preview ? 'Target' : restingLabel;
            caption.textContent = preview ? 'Current ' + measured + ' °C' : original;
            editing = preview;
        }
    }
    function sync() {
        range.value = target.validity.valid ? target.value : target.defaultValue;
        display(target.validity.valid && target.valueAsNumber !== Number(target.defaultValue));
    }
    function submit() {
        target.value = range.value;
        changed();
        sync();
        if (!apply.disabled) apply.click();
    }
    function position(event) {
        const x = event.clientX - bounds.left - bounds.width / 2;
        const y = event.clientY - bounds.top - bounds.height / 2;
        const radius = Math.hypot(x, y) / bounds.width;
        if (radius < .27 || radius > .62) return false;
        let angle = (Math.atan2(y, x) * 180 / Math.PI + 225) % 360;
        if (angle > 276 && angle < 354) return false;
        if (angle > 270) angle = angle < 315 ? 270 : 0;
        range.value = String(min + angle * span / 270);
        display(true);
        return true;
    }
    path.onpointerdown = event => {
        if (!event.isPrimary || event.button !== 0 || pointer !== null) return;
        try { path.setPointerCapture(event.pointerId); } catch { return; }
        event.preventDefault();
        pointer = event.pointerId;
        bounds = dial.getBoundingClientRect();
        position(event);
    };
    path.onpointermove = event => { if (pointer === event.pointerId) position(event); };
    path.onpointerup = event => {
        if (pointer !== event.pointerId) return;
        pointer = null;
        if (position(event)) submit(); else sync();
    };
    path.onlostpointercapture = path.onpointercancel = event => {
        if (pointer === event.pointerId) { pointer = null; sync(); }
    };
    const adjusts = k => ['ArrowUp','ArrowDown','ArrowLeft','ArrowRight','PageUp','PageDown','Home','End'].includes(k);
    range.onkeydown = event => {
        if (event.key === 'Escape') { key = false; sync(); }
        else if (adjusts(event.key)) key = true;
    };
    range.oninput = () => display(true);
    range.onchange = () => { if (!key) submit(); };
    range.onkeyup = event => { if (key && adjusts(event.key)) { key = false; submit(); } };
    range.onblur = () => { if (key) { key = false; sync(); } };
    sync();
    return sync;
}
