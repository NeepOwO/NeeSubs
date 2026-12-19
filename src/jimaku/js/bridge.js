// Single ordered connection queue. Keep only the most recent level under load.
(() => {
  const queue = [];
  let active = false, offline = false, grace, retry, stream;
  // A persistent connection identifies a live window even when Chrome throttles timers.
  function watch() {
    stream = new EventSource('./watch');
    stream.onmessage = e => {
      if (e.data === 'focus') window.focus();
      if (e.data === 'ready') window.dispatchEvent(new Event('vmic-sync'));
    };
    stream.onerror = () => {
      stream.close();
      retry = setTimeout(watch, 1500);
    };
  }
  window.addEventListener('pagehide', () => {
    clearTimeout(retry);
    stream?.close();
  });
  window.addEventListener('pageshow', e => { if (e.persisted) watch(); });
  window.addEventListener('DOMContentLoaded', watch);
  window.nativeCaption = msg => {
    if (msg.type === 'level' && queue.length) return;
    if (queue.length >= 32) queue.shift();
    queue.push(msg);
    if (!active) drain();
  };
  async function drain() {
    active = true;
    const pill = document.querySelector('#pillObs');
    while (queue.length) {
      let ok = false, preview = false;
      try {
        const response = await fetch('./event', {method:'POST', body:JSON.stringify(queue.shift()),
          signal:AbortSignal.timeout(2500), redirect:'error'});
        ok = response.ok;
        preview = response.status === 202;
      } catch {}
      if (ok) {
        clearTimeout(grace);
        const recovered = offline;
        offline = false;
        window.dispatchEvent(new Event('vmic-ready'));
        if (recovered) window.dispatchEvent(new Event('vmic-sync'));
      }
      pill.className = 'pill ' + (preview ? 'busy' : ok ? 'on' : 'err');
      pill.querySelector('span').textContent = preview
        ? (window.i18n.lang === 'ru' ? 'Только предпросмотр' : 'Preview only')
        : ok ? 'NeeSubs ✓' : (window.i18n.lang === 'ru' ? 'Переподключение к OBS…' : 'Reconnecting to OBS…');
      if (!ok) {
        queue.length = 0;
        if (!offline) {
          offline = true;
          // A single missed POST must not tear down the microphone.
          grace = setTimeout(() => {
            if (offline) window.dispatchEvent(new Event('vmic-disconnected'));
          }, 10000);
        }
      }
    }
    active = false;
  }
})();
