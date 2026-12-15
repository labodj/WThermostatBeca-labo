
// Work entirely on the unsaved form. The controller numbers Sunday as day 0.
(() => {
    const conflict = document.querySelector('#conflict');
    if (conflict) {
        const details = document.createElement('details');
        details.innerHTML = '<summary>Full program comparison</summary>';
        const differences = conflict.cloneNode(false);
        differences.removeAttribute('id');
        differences.createCaption().textContent = 'Differences (draft / current)';
        differences.append(conflict.rows[0].cloneNode(true));
        for (const row of Array.from(conflict.rows).slice(1)) {
            const values = Array.from(row.cells).slice(1).map(cell => cell.textContent.trim().split(' / '));
            if (values[0][0] !== values[1][0] || Number(values[0][1]) !== Number(values[1][1]))
                differences.append(row.cloneNode(true));
        }
        conflict.before(details);
        details.append(conflict);
        if (differences.rows.length > 1) details.before(differences);
        else details.open = true;
        return;
    }
    const grid = document.querySelector('.schedules');
    if (!grid) return;
    const form = grid.closest('form');
    const groups = Array.from(grid.children);
    const groupFor = day => day === 0 ? 2 : day === 6 ? 1 : 0;
    const fields = group => groups[group].querySelectorAll('input');
    const dayAtLoad = Number(grid.dataset.day);
    const minuteAtLoad = Number(grid.dataset.minute);
    const clockKnown = dayAtLoad >= 0 && minuteAtLoad >= 0;
    const weekdays = ['Sun','Mon','Tue','Wed','Thu','Fri','Sat'];
    const offset = Number(grid.dataset.offset) || 0;
    const dayName = day => weekdays[(day - offset + 7) % 7];
    function timeText(minute) {
        return String(Math.floor(minute / 60)).padStart(2, '0') + ':' + String(minute % 60).padStart(2, '0');
    }
    const panel = document.createElement('section');
    panel.className = 'schedule-view';
    panel.innerHTML = '<div class="segments" role="group" aria-label="Schedule group"></div>' +
        '<div class="timeline" aria-hidden="true"></div><div class="ticks" aria-hidden="true"><span>00</span><span>06</span><span>12</span><span>18</span><span>24</span></div>' +
        '<details><summary>Day profile</summary><label>Preview day<select></select></label><ul></ul><p class="next"></p></details>';
    grid.before(panel);
    form.classList.add('editor');
    const select = panel.querySelector('select');
    for (const day of [1, 2, 3, 4, 5, 6, 0]) select.add(new Option(dayName(day), day));
    select.value = String(clockKnown ? dayAtLoad : 1);
    const bar = panel.querySelector('.timeline'), list = panel.querySelector('ul');
    const nextPeriod = panel.querySelector('.next');
    const summary = panel.querySelector('summary');
    const save = form.querySelector('button[type=submit]');
    const footer = save.parentNode;
    footer.className = 'schedule-save';
    const status = document.createElement('span');
    status.setAttribute('role','status');
    status.id = 'schedule-status';
    const fix = document.createElement('button');
    fix.type = 'button';
    fix.textContent = 'Go to field';
    footer.prepend(status, fix);
    save.textContent = 'Save schedule';
    const names = [dayName(1) + '–' + dayName(5),dayName(6),dayName(0)];
    const allFields = Array.from(grid.querySelectorAll('input'));
    const original = allFields.map(input => input.value);
    const minimum = Number(grid.dataset.min), maximum = Number(grid.dataset.max);
    const discard = document.createElement('button');
    discard.type = 'button';
    discard.textContent = 'Discard';
    save.before(discard);
    let undoCopy, dirty = false, needsRead = false;
    const baseline = form.elements.baseline;
    // The first three bytes identify model, temperature scale and day offset.
    // Persist only edited fields, never cookies, tokens or an entire form.
    const profile = baseline.value.slice(0,6);
    const storageKey = 'schedule-draft';
    let draft;
    try {
        const saved = JSON.parse(sessionStorage.getItem(storageKey));
        if (Array.isArray(saved?.edits) && saved.edits.length <= allFields.length &&
            saved.edits.every(e => Array.isArray(e) && Number.isInteger(e[0]) && allFields[e[0]] &&
                typeof e[1] === 'string' && typeof e[2] === 'string')) draft = saved;
    } catch {}
    function saveDraft(edits) {
        if (draft) return;
        try {
            if (!edits.length) sessionStorage.removeItem(storageKey);
            else sessionStorage.setItem(storageKey,JSON.stringify({profile,edits:edits.map(input => {
                const i = allFields.indexOf(input);
                return [i,original[i],input.value];
            })}));
        } catch {} // Private browsing may disable storage. Keep the unload warning.
    }
    function restoreDraft() {
        if (!draft) return;
        const edits = draft.edits.filter(([i,,value]) => changed(allFields[i],value));
        if (!edits.length) { draft = null; saveDraft([]); return; }
        const box = document.createElement('section');
        box.className = 'recovery';
        const other = profile !== draft.profile;
        const title = document.createElement('h2');
        title.textContent = other ? 'Program format changed · review only' :
            edits.some(([i,base]) => changed(allFields[i],base)) ?
                'Controller changed · compare draft' : 'Unsaved draft in this tab';
        box.append(title);
        for (const [i,,value] of edits) {
            const input = allFields[i], row = document.createElement('div');
            row.textContent = names[Math.floor(i/12)] + ' · ' + (Math.floor(i/2)%6+1) +
                (input.type === 'time' ? ' start ' : ' target ') + input.value + ' → ' + (value || 'empty');
            box.append(row);
        }
        form.before(box);
        form.inert = true;
        for (const restore of other ? [false] : [true,false]) {
            const button = document.createElement('button');
            button.type = 'button';
            button.textContent = restore ? 'Restore draft' : 'Discard draft';
            button.onclick = () => {
                if (restore) for (const [i,,value] of edits) allFields[i].value = value;
                draft = null;
                form.inert = false;
                box.remove();
                const tab = tabs[Math.floor(edits[0][0]/12)];
                tab.click();
                tab.focus();
            };
            box.append(button);
        }
    }
    function protect(event) { event.preventDefault(); event.returnValue = ''; }
    function changed(input, value) {
        return input.type === 'number' && input.value !== '' ? Number(value) !== input.valueAsNumber : value !== input.value;
    }
    function discardEdits() {
        for (const [i,input] of allFields.entries()) input.value = original[i];
        undoCopy = null;
        draw();
    }
    discard.onclick = discardEdits;
    form.addEventListener('submit', async event => {
        if (event.defaultPrevented) return;
        event.preventDefault();
        if (save.disabled || form.inert || needsRead) return;
        const controller = new AbortController();
        const timer = setTimeout(() => controller.abort(),10000);
        const options = {signal:controller.signal,cache:'no-store'};
        let error = 'Outcome unknown';
        try {
            form.inert = true;
            status.textContent = 'Sending…';
            const response = await fetch(form.action,{...options,method:'POST',body:new URLSearchParams(new FormData(form))});
            if (response.status === 409) error = 'Program changed';
            else if ([400,401,403].includes(response.status)) error = 'Request rejected';
            if (!response.ok) throw Error();
            status.textContent = 'Checking controller…';
            // Read back the program, including the new opaque baseline. A
            // pending MCU write has no form yet. Never repeat the POST.
            for (const delay of [350,1650]) {
                await new Promise(resolve => { setTimeout(resolve,delay); });
                const read = await fetch('/thermostat_schedules',options);
                if (!read.ok) throw Error();
                const doc = new DOMParser().parseFromString(await read.text(),'text/html');
                const fresh = doc.querySelector('.schedules')?.closest('form');
                if (!fresh) continue;
                if (fresh.elements.csrf.value !== form.elements.csrf.value ||
                    fresh.elements.baseline.value.slice(0,6) !== profile ||
                    allFields.some(input => changed(input,fresh.elements.namedItem(input.name).value))) {
                    error = 'Controller reports a different program';
                    throw Error();
                }
                baseline.value = fresh.elements.baseline.value;
                allFields.forEach((input,i) => { original[i] = input.value; });
                undoCopy = null;
                draw();
                status.textContent = 'Program confirmed';
                return;
            }
            throw Error();
        } catch {
            needsRead = true;
            save.disabled = true;
            status.textContent = error;
            const check = document.createElement('a');
            check.href = '/thermostat_schedules';
            check.textContent = 'Check program';
            footer.append(check);
        } finally {
            form.inert = false;
            clearTimeout(timer);
        }
    });
    const tabs = groups.map((group,i) => {
        const tab = document.createElement('button');
        tab.type = 'button';
        tab.textContent = names[i];
        panel.firstChild.append(tab);
        tab.onclick = () => {
            select.value = String(clockKnown && groupFor(dayAtLoad) === i ? dayAtLoad : [1,6,0][i]);
            draw();
        };
        const legend = group.querySelector('legend');
        legend.insertAdjacentHTML('afterend','<div class="columns" aria-hidden="true"><span>Period</span><span>Starts at</span><span>Target (°C)</span></div>');
        group.querySelectorAll('.schedule-period').forEach((row,index) => { row.dataset.period = index+1; });
        return tab;
    });

    function readGroup(group) {
        const inputs = fields(group);
        const periods = [];
        for (let i = 0; i < inputs.length; i += 2) {
            const time = inputs[i], temp = inputs[i + 1];
            const field = !time.validity.valid ? time : !temp.validity.valid ? temp : null;
            if (field) return {field, message: field.validationMessage};
            const value = temp.valueAsNumber;
            if ((value < minimum || value > maximum) && changed(temp,original[group * 12 + i + 1])) {
                return {field:temp, message:'Keep the original or enter ' + minimum + '–' + maximum + ' °C.'};
            }
            let minute = time.valueAsNumber / 60000;
            const previous = periods.length ? periods[periods.length - 1].minute : 0;
            if (i === 10 && minute === 0 && previous > 0) minute = 1440;
            if (minute < previous) return {field: time, message: 'Start at or after ' + timeText(previous) + '.'};
            periods.push({minute, temp:value});
        }
        return periods;
    }

    let marked;
    function draw() {
        bar.replaceChildren();
        list.replaceChildren();
        summary.textContent = 'Day profile';
        const program = groups.map((_, i) => readGroup(i));
        const day = Number(select.value), selected = groupFor(day);
        groups.forEach((g,i) => {
            g.hidden = i !== selected;
            tabs[i].setAttribute('aria-pressed', String(i === selected));
        });
        if (marked) {
            marked.removeAttribute('aria-invalid');
            marked.removeAttribute('aria-describedby');
            marked = null;
        }
        const invalid = program.findIndex(p => p.field);
        const edits = allFields.filter((input,i) => {
            const different = changed(input,original[i]);
            input.classList.toggle('modified',different);
            return different;
        });
        dirty = edits.length > 0;
        saveDraft(edits);
        if (dirty) window.addEventListener('beforeunload',protect);
        else window.removeEventListener('beforeunload',protect);
        discard.hidden = !dirty;
        save.textContent = dirty ? 'Save ' + edits.length + (edits.length === 1 ? ' change' : ' changes') : 'Save schedule';
        undo.hidden = !undoCopy;
        save.disabled = needsRead || invalid >= 0 || !dirty;
        fix.hidden = invalid < 0;
        if (invalid >= 0) {
            const {field, message} = program[invalid];
            marked = field;
            field.setAttribute('aria-invalid', 'true');
            field.setAttribute('aria-describedby', status.id);
            status.textContent = names[invalid] + ' · Period ' + field.closest('fieldset').dataset.period +
                (field.type === 'time' ? ' · Start: ' : ' · Target: ') + message;
            fix.onclick = () => { tabs[invalid].click(); field.focus(); field.scrollIntoView({block:'center'}); };
            if (field === document.activeElement) field.scrollIntoView({block:'nearest'});
            nextPeriod.textContent = '';
            return;
        }
        status.textContent = '';
        if (edits.length === 1) {
            const input = edits[0], row = input.closest('.schedule-period');
            const group = groups.indexOf(row.parentElement);
            status.textContent = names[group] + ' · ' + (input.type === 'time' ? 'Period ' + row.dataset.period :
                row.querySelector('[type=time]').value) + ' · ' + original[allFields.indexOf(input)] +
                ' → ' + input.value + (input.type === 'number' ? ' °C' : '');
        } else if (dirty) status.textContent = 'Unsaved changes';
        const previous = program[groupFor((day + 6) % 7)];
        const periods = [{minute: 0, temp: previous[5].temp}, ...program[groupFor(day)]];
        periods.forEach(({minute, temp}, i) => {
            const end = i + 1 < periods.length ? periods[i + 1].minute : 1440;
            if (end === minute) return;
            const label = timeText(minute) + '–' + timeText(end) + ' · ' + temp + ' °C';
            const segment = document.createElement('span');
            segment.style.flexGrow = end - minute;
            // Fixed temperature scale keeps the three days visually comparable.
            segment.style.height = Math.max(8, Math.min(70, 32 + (temp - 16) * 3)) + '%';
            segment.dataset.temp = temp + '°';
            segment.title = label;
            bar.append(segment);
            const item = document.createElement('li');
            item.textContent = label;
            list.append(item);
        });
        if (!clockKnown) {
            nextPeriod.textContent = 'Next period available when the thermostat clock is set.';
            return;
        }
        // A carried period can also be the last of six coincident starts.
        // Match the controller's actual change of period, even at midnight.
        function active(d, minute) {
            let item = program[groupFor((d + 6) % 7)][5];
            for (const period of program[groupFor(d)]) {
                if (period.minute > minute) break;
                item = period;
            }
            return item;
        }
        const now = active(dayAtLoad,minuteAtLoad);
        if (day === dayAtLoad) summary.textContent += ' · ' + dayName(day) + ' ' + timeText(minuteAtLoad) + ' · ' + now.temp + ' °C';
        let next;
        for (let offset = 0; offset <= 7 && !next; ++offset) {
            const d = (dayAtLoad + offset) % 7;
            for (const minute of [0,...program[groupFor(d)].map(p => p.minute)]) {
                const at = offset * 1440 + minute;
                if (minute === 1440 || at <= minuteAtLoad) continue;
                const period = active(d,minute);
                if (period !== now) { next = {at,temp:period.temp}; break; }
            }
        }
        if (!next) { nextPeriod.textContent = ''; return; }
        const nextDay = (dayAtLoad + Math.floor(next.at / 1440)) % 7;
        nextPeriod.textContent = 'Next period at page load (' + dayName(dayAtLoad) + ' ' + timeText(minuteAtLoad) +
            '): ' + dayName(nextDay) + ' ' + timeText(next.at % 1440) + ' · ' + next.temp + ' °C';
    }

    const undo = document.createElement('button');
    undo.textContent = 'Undo copy';
    undo.type = 'button';
    discard.before(undo);
    undo.onclick = () => {
        for (const [input,value] of undoCopy) input.value = value;
        undoCopy = null;
        draw();
    };
    groups.forEach((group, i) => {
        const targets = groups.map((_,j) => j).filter(j => j !== i);
        const destination = document.createElement('select');
        destination.setAttribute('aria-label','Copy destination');
        for (const j of targets) destination.add(new Option(names[j],j));
        destination.add(new Option('Both other groups','both'));
        const copy = document.createElement('button');
        copy.type = 'button';
        copy.textContent = 'Copy to';
        const tools = document.createElement('div');
        tools.className = 'copy-tools';
        tools.append(copy,destination);
        group.append(tools);
        copy.onclick = () => {
            if (readGroup(i).field) return;
            const source = fields(i);
            const affected = destination.value === 'both' ? targets : [Number(destination.value)];
            undoCopy = [];
            for (const j of affected) fields(j).forEach((input,k) => {
                if (changed(input,source[k].value)) {
                    undoCopy.push([input,input.value]);
                    input.value = source[k].value;
                }
            });
            if (!undoCopy.length) undoCopy = null;
            draw();
        };
    });
    select.onchange = draw;
    form.addEventListener('input', event => {
        if (undoCopy && undoCopy.some(([input]) => input === event.target)) undoCopy = null;
        draw();
    });
    const key = location.hash.slice(1);
    const field = /^[wau][1-6]h$/.test(key) && form.elements.namedItem(key);
    if (field) {
        tabs[groups.indexOf(field.closest('.schedule-period').parentElement)].click();
        field.focus();
    } else draw();
    restoreDraft();
})();
