// Single ordered connection queue. Keep only the most recent level under load.
(() => {
  const queue = [];
  let active = false;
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
      if (ok) window.dispatchEvent(new Event('vmic-ready'));
      pill.className = 'pill ' + (preview ? 'busy' : ok ? 'on' : 'err');
      pill.querySelector('span').textContent = preview
        ? (window.i18n.lang === 'ru' ? 'Только предпросмотр' : 'Preview only')
        : ok ? 'NeeSubs ✓' : 'OBS · disconnected';
      if (!ok) {
        queue.length = 0;
        if (window.jimakuApp?.engine.running) window.jimakuApp.stopEngine(true);
      }
    }
    active = false;
  }
})();
