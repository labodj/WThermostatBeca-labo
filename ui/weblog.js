var ws = null;
var pt = null;

function ping() {
    if (ws && ws.readyState === 1) ws.send('heartbeat');
}

function msg(message) {
    if (eb('pauseLog').checked) return;
    const log = eb('t1');
    log.value = (log.value + message).slice(-65536);
    log.scrollTop = log.scrollHeight;
}

function wsinit() {
    const url = (location.protocol === 'https:' ? 'wss://' : 'ws://') + location.host + '/wslog';
    msg('Connecting to ' + url + '\n');
    try {
        ws = new WebSocket(url, ['log']);
    } catch (error) {
        msg('Failed to connect\n');
        setTimeout(wsinit, 3000);
        return;
    }
    ws.onopen = function () {
        msg('Connected\n');
        clearInterval(pt);
        pt = setInterval(ping, 3000);
    };
    ws.onmessage = event => msg(event.data + '\n');
    ws.onclose = function (event) {
        clearInterval(pt);
        ws = null;
        msg('WebSocket Connection Closed! ' + event.reason + '\n\n');
        setTimeout(wsinit, 3000);
    };
    ws.onerror = () => msg('WebSocket Error!\n\n');
}

if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', wsinit, {once: true});
else wsinit();
