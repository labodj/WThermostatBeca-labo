// The same forms remain usable without scripting, including in recovery mode.
document.addEventListener('invalid', event => {
    const section = event.target.closest('details');
    if (section) section.open = true;
}, true);
if (location.hash === '#mqtt' && eb('mqtt')) eb('mqtt').open = true;

const capacity = eb('capacity');
if (capacity) {
    const file = document.querySelector('[name=update]');
    const status = document.createElement('small');
    status.setAttribute('role','status');
    file.after(status);
    file.onchange = () => {
        const size = file.files[0]?.size, limit = Number(capacity.textContent);
        const error = size > limit ? 'File exceeds OTA capacity' : '';
        file.setCustomValidity(error);
        status.textContent = size === undefined ? '' : size + ' / ' + limit + ' B · ' + (error || 'Fits');
    };
    file.form.addEventListener('submit', () => {
        try { sessionStorage.setItem('ota-boot', file.form.elements.csrf.value); } catch {}
    });
} else if (location.pathname === '/firmware' && document.querySelector('h1')?.textContent === 'Update successful.') {
    const status = document.createElement('p');
    status.setAttribute('role','status');
    document.querySelector('main').append(status);
    let boot;
    try { boot = sessionStorage.getItem('ota-boot'); } catch {}
    if (boot) {
        status.textContent = 'Waiting for restart…';
        let attempts = 0;
        async function checkBoot() {
            try {
                const response = await fetch('/firmware',{cache:'no-store',signal:AbortSignal.timeout(5000)});
                const page = new DOMParser().parseFromString(await response.text(),'text/html');
                const token = page.querySelector('[name=csrf]')?.value;
                if (response.ok && token && token !== boot) {
                    status.textContent = 'Online · ' + page.querySelector('.identity').textContent.trim();
                    try { sessionStorage.removeItem('ota-boot'); } catch {}
                    return;
                }
            } catch {}
            if (++attempts < 16) setTimeout(checkBoot,4000);
            else status.textContent = 'Restart not confirmed. Open Home to check the device.';
        }
        setTimeout(checkBoot,4000);
    }
}
