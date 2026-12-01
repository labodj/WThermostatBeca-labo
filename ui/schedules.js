
// Work entirely on the unsaved form. The controller numbers Sunday as day 0.
(() => {
    const grid = document.querySelector('.schedules');
    if (!grid) return;
    const form = grid.closest('form');
    const groups = Array.from(grid.children);
    const groupFor = day => day === 0 ? 2 : day === 6 ? 1 : 0;
    const fields = group => groups[group].querySelectorAll('input');
    const dayAtLoad = Number(grid.dataset.day);
    const minuteAtLoad = Number(grid.dataset.minute);
    const clockKnown = dayAtLoad >= 0 && minuteAtLoad >= 0;
    const dayName = day => 'Day ' + (day || 7);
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
    const names = ['Days 1–5','Day 6','Day 7'];
    const allFields = Array.from(grid.querySelectorAll('input'));
    const signature = () => allFields.map(input => input.type === 'number' ? input.valueAsNumber : input.value).join('|');
    const original = signature();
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
            let minute = time.valueAsNumber / 60000;
            const previous = periods.length ? periods[periods.length - 1].minute : 0;
            if (i === 10 && minute === 0 && previous > 0) minute = 1440;
            if (minute < previous) return {field: time, message: 'Start at or after ' + timeText(previous) + '.'};
            periods.push({minute, temp: temp.valueAsNumber});
        }
        return periods;
    }

    let marked;
    function draw() {
        bar.replaceChildren();
        list.replaceChildren();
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
        const dirty = signature() !== original;
        save.disabled = invalid >= 0 || !dirty;
        fix.hidden = invalid < 0;
        if (invalid >= 0) {
            const {field, message} = program[invalid];
            marked = field;
            field.setAttribute('aria-invalid', 'true');
            field.setAttribute('aria-describedby', status.id);
            status.textContent = names[invalid] + ' · Period ' + field.closest('fieldset').dataset.period +
                (field.type === 'time' ? ' · Start: ' : ' · Target: ') + message;
            fix.onclick = () => { tabs[invalid].click(); field.focus(); };
            nextPeriod.textContent = '';
            return;
        }
        status.textContent = dirty ? 'Unsaved changes' : '';
        const previous = program[groupFor((day + 6) % 7)];
        const periods = [{minute: 0, temp: previous[5].temp}, ...program[groupFor(day)]];
        periods.forEach(({minute, temp}, i) => {
            const end = i + 1 < periods.length ? periods[i + 1].minute : 1440;
            if (end === minute) return;
            const label = timeText(minute) + '–' + timeText(end) + ' · ' + temp + ' °C';
            const segment = document.createElement('span');
            segment.style.flexGrow = end - minute;
            segment.style.height = (35 + (temp - 5) * 2) + '%';
            segment.style.opacity = String(Math.max(.4, Math.min(1, .5 + (temp - 16) * .1)));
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
        // At midnight the new day's entries take precedence over a terminal 00:00.
        let next;
        for (let offset = 0; offset <= 1; ++offset) {
            for (const period of program[groupFor((dayAtLoad + offset) % 7)]) {
                const at = offset * 1440 + period.minute;
                if (at > minuteAtLoad && (!next || at <= next.at)) next = {at, temp: period.temp};
            }
        }
        const nextDay = (dayAtLoad + Math.floor(next.at / 1440)) % 7;
        nextPeriod.textContent = 'Next period at page load (' + dayName(dayAtLoad) + ' ' + timeText(minuteAtLoad) +
            '): ' + dayName(nextDay) + ' ' + timeText(next.at % 1440) + ' · ' + next.temp + ' °C';
    }

    groups.forEach((group, i) => {
        const copy = document.createElement('button');
        copy.type = 'button';
        copy.textContent = 'Copy to other groups';
        group.append(copy);
        copy.onclick = () => {
            if (readGroup(i).field || !confirm('Copy ' + group.querySelector('legend').textContent + ' to both other groups?')) return;
            const source = fields(i);
            groups.forEach((_, j) => {
                if (i !== j) fields(j).forEach((input, k) => { input.value = source[k].value; });
            });
            draw();
            if (!save.disabled) status.textContent = 'Copied. Save to apply.';
        };
    });
    select.onchange = draw;
    form.addEventListener('input', draw);
    draw();
})();
