/*
 * jimakuChan v2 – オーバーレイ（表示専用）
 *
 * 受信経路（どれでも同じメッセージ形式）：
 *   1. BroadcastChannel('jimakuChan')      … 同じブラウザ内（設定画面の iframe / 別ウィンドウ）
 *   2. window 'jimakuChan' DOM イベント     … OBS ブラウザソース（obs-websocket → obs-browser emit_event）
 *   3. window.postMessage                    … iframe 親からの直接送信
 *
 * メッセージ：
 *   {type:'config', config:{...}}                       表示設定
 *   {type:'text', slot:0-3, text:'', interim:'', animate:bool}   行の更新（slot0=認識，1..3=翻訳）
 *   {type:'clear', slots:[0,1,2,3]}                     行を消す
 *   {type:'level', v:0-1}                               声の大きさ（loudReact が有効なときだけ使う．認識中の行を拡大）
 *   {type:'ping'}                                       生存確認 → 'pong' を返す（BroadcastChannel のみ）
 */
(function () {
  'use strict';

  const stage = document.getElementById('stage');
  const lines = [0, 1, 2, 3].map(i => document.getElementById('line' + i));
  const txts = lines.map(l => l.querySelector('.win > .txt'));
  const wins = lines.map(l => l.querySelector('.win'));
  const mks = lines.map(l => l.querySelector('.mk.mkl'));
  const params = new URLSearchParams(location.search);
  const isPreview = params.get('preview') === '1';
  const inOBS = !!window.obsstudio || location.protocol === 'file:';
  const isPopup = params.get('popup') === '1';
  // 透過は OBS ブラウザソース内（または ?transparent=1）でのみ有効．ポップアップ窓は常に背景色（クロマキー用）
  const allowTransparent = (inOBS || params.get('transparent') === '1') && !isPopup;
  let previewMode = 'auto';   // 'auto' | 'color' | 'checker' | 'black'
  document.body.classList.toggle('preview', isPreview);

  const DEFAULT = {
    pageHold: 1500, bgcolor: '#00ff00', bgTransparent: true, strokeMode: 'round',
    textAlign: 'center', vAlign: 'bottom', whiteSpace: 'normal',
    theme: 'outline', anim: 'none', boxColor: 'rgba(0,0,0,0.55)', boxRadius: 12,
    lines: [
      { font: 'M PLUS Rounded 1c', size: 25, weight: 900, color: '#ffffff', strokeColor: '#000000', strokeWidth: 6 },
      { font: 'M PLUS Rounded 1c', size: 25, weight: 900, color: '#ffffff', strokeColor: '#000000', strokeWidth: 6 },
      { font: 'M PLUS Rounded 1c', size: 25, weight: 900, color: '#ffffff', strokeColor: '#000000', strokeWidth: 6 },
      { font: 'M PLUS Rounded 1c', size: 25, weight: 900, color: '#ffffff', strokeColor: '#000000', strokeWidth: 6 },
    ],
    lineSpacing: [0, 0, 0],
    interimLeft: ' << ', interimRight: ' >>',
    keepHeight: false, loudReact: false, loudStrength: 'mid',
  };
  let cfg = JSON.parse(JSON.stringify(DEFAULT));
  let lastCfgKey = null;                    // 直前に適用した設定（ts を除く JSON）．同一なら再適用しない（fade-out 中の再描画を避ける）
  const STORE_KEY = 'jimakuChan_v2_overlayConfig';
  const cfgKey = c => { try { return JSON.stringify(Object.assign({}, c || {}, { ts: 0 })); } catch (e) { return String(Math.random()); } };

  // ---- 設定の適用 -------------------------------------------------------
  function applyConfig(c, { persist = false } = {}) {
    const key = cfgKey(c);
    if (key === lastCfgKey) return;         // 変更なし（ハートビート等）
    lastCfgKey = key;
    if (persist && c && !isPreview) { try { localStorage.setItem(STORE_KEY, JSON.stringify(c)); } catch (e) {} }   // 再読み込み後も最新設定で起動できるように
    cfg = Object.assign({}, DEFAULT, c || {});
    cfg.lines = (c && c.lines ? c.lines : []).map((l, i) => Object.assign({}, DEFAULT.lines[i], l || {}));
    while (cfg.lines.length < 4) cfg.lines.push(Object.assign({}, DEFAULT.lines[cfg.lines.length]));

    cfg.pageHold = Math.max(0, Math.min(4000, Number(cfg.pageHold) || 0));
    applyBackground();
    stage.dataset.valign = cfg.vAlign;
    stage.dataset.align = cfg.textAlign;
    stage.dataset.theme = cfg.theme;
    stage.dataset.anim = cfg.anim;
    stage.dataset.loud = cfg.loudReact ? (cfg.loudStrength || 'mid') : 'off';
    stage.classList.toggle('keep-height', !!cfg.keepHeight);
    stage.style.setProperty('--box', cfg.boxColor);
    stage.style.setProperty('--radius', cfg.boxRadius + 'px');
    stage.style.setProperty('--interim-opacity', String(Math.max(0, Math.min(100, Number(cfg.interimOpacity ?? 100))) / 100));
    cfg.lines.forEach((l, i) => {
      const el = lines[i];
      el.dataset.stroke = cfg.strokeMode === 'sharp' ? 'sharp' : 'round';
      el.dataset.wrap = cfg.pageHold ? 'page' : isTicker(i) ? 'nowrap' : 'wrap';
      el.classList.toggle('is-hidden', !(Number(l.size) > 0));   // サイズ 0 = その行を表示しない（翻訳だけ出したい等）
      const px = (Number(l.strokeWidth) || 0) * 4 / 3;               // pt → px
      const extra = themeShadows(cfg.theme, px, l.strokeColor);
      if (cfg.strokeMode === 'sharp') { el.style.setProperty('--extra-shadow', extra || 'none'); el.style.setProperty('--stroke-shadow', 'none'); }
      else { const d = dilateShadows(px, l.strokeColor); el.style.setProperty('--stroke-shadow', [d, extra].filter(Boolean).join(',') || 'none'); el.style.setProperty('--extra-shadow', 'none'); }
      el.style.setProperty('--font', quoteFont(l.font));
      el.style.setProperty('--size', l.size + 'pt');
      el.style.setProperty('--weight', l.weight);
      el.style.setProperty('--color', l.color);
      el.style.setProperty('--sc', l.strokeColor);
      el.style.setProperty('--sw', l.strokeWidth + 'pt');
      el.style.setProperty('--gap', (i < 3 ? (cfg.lineSpacing[i] || 0) : 0) + 'px');
      el.style.setProperty('--glow', l.strokeColor);
    });
    setLoud(0);
    // 保持しているテキストを再描画（マーカー変更などを反映）．フェード消去中の行は消去を中断しない
    state.forEach((s, i) => { const fading = lines[i].classList.contains('fade-out'); render(i, false); reflow(i); if (fading) lines[i].classList.add('fade-out'); });
  }
  function applyBackground() {
    let bg = cfg.bgcolor, checker = false;
    if (isPreview) {
      const mode = previewMode === 'auto' ? (cfg.bgTransparent ? 'checker' : 'color') : previewMode;
      if (mode === 'checker') { bg = 'transparent'; checker = true; }
      else if (mode === 'black') bg = '#000';
    } else if (allowTransparent && cfg.bgTransparent) {
      bg = 'transparent';
    }
    document.documentElement.style.setProperty('--bg', bg);
    document.body.classList.toggle('checker', checker);
  }
  // 縁取り：半径 r(px) の円周上に影を並べて文字を膨張させる（角が丸くなめらか）
  const shadowCache = new Map();
  function dilateShadows(r, color) {
    if (!(r > 0.3)) return '';
    const key = r.toFixed(2) + '|' + color;
    if (shadowCache.has(key)) return shadowCache.get(key);
    const out = [];
    const step = Math.max(1.4, r / 6);                    // リング間隔（最大 6 リング）
    for (let rr = r; rr > 0.4; rr -= step) {
      const n = Math.min(36, Math.max(8, Math.round(2 * Math.PI * rr / 1.5)));  // 隣接影の間隔 ≒1.5px
      for (let i = 0; i < n; i++) {
        const a = 2 * Math.PI * i / n + (rr === r ? 0 : 0.2);
        out.push((rr * Math.cos(a)).toFixed(2) + 'px ' + (rr * Math.sin(a)).toFixed(2) + 'px 0 ' + color);
      }
    }
    const v = out.join(',');
    shadowCache.set(key, v);
    return v;
  }
  function themeShadows(theme, r, color) {
    if (theme === 'glow') return `0 0 ${(r * 2 + 6).toFixed(1)}px ${color}, 0 0 ${(r * 4 + 14).toFixed(1)}px ${color}`;
    if (theme === 'shadow') return `0 ${(r * .8 + 3).toFixed(1)}px ${(r * 1.5 + 8).toFixed(1)}px rgba(0,0,0,.6)`;
    return '';
  }
  function quoteFont(f) {
    if (!f) return "'M PLUS Rounded 1c'";
    return f.split(',').map(s => { s = s.trim().replace(/^['"]|['"]$/g, ''); return "'" + s.replace(/'/g, "\\'") + "'"; }).join(', ');
  }

  // ---- テキスト描画 -----------------------------------------------------
  const state = [0, 1, 2, 3].map(() => ({ text: '', interim: '' }));
  // 「1行表示」（行ごとの nowrap；未指定なら旧来の全体設定 whiteSpace に従う）：折り返さず 1 行で表示し，最新（右端）が常に見える．
  // 表示内容の更新・消え方は通常表示と同じ（新しい文で置き換え，タイマーで消える）．蓄積はしない（2026-08-17 西村指示）
  const isTicker = i => { const l = cfg.lines[i] || {}; return typeof l.nowrap === 'boolean' ? l.nowrap : cfg.whiteSpace === 'nowrap'; };

  function esc(s) { return String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;'); }

  /*
   * 1 行表示（ティッカー）の左マーカー：
   *   認識中マーカー（既定 '<<' '>>'）は従来どおり「途中結果」にだけ付く．
   *   ただし途中結果が長くなって左の '<<' が窓の外へ流れ出てしまうときだけ，
   *   そのマーカーを行の左端に貼り付けて残す（v1 と同じ見え方・2026-08-27 西村指示）．
   *   判定は必ず「マーカーを本文に入れて描いた状態」の幅で行うので，付いたり外れたりで振動しない．
   */
  const markL = () => String(cfg.interimLeft == null ? '' : cfg.interimLeft);
  const markR = () => String(cfg.interimRight == null ? '' : cfg.interimRight);
  const hasInter = i => !!(state[i].interim && state[i].interim.length);

  // pinLeft=true … 本文から左マーカーを外す（代わりに行の左端の .mk が出る）
  function paint(i, pinLeft) {
    const s = state[i], txt = txts[i];
    const inter = hasInter(i) ? (pinLeft ? '' : markL()) + s.interim + markR() : '';
    txt.dataset.text = (s.text || '') + inter;
    txt.innerHTML = esc(s.text || '') + (inter ? '<span class="interim">' + esc(inter) + '</span>' : '');
  }
  function plainOf(i) { return (state[i].text || '') + (hasInter(i) ? markL() + state[i].interim + markR() : ''); }

  function updatePin(i) {
    const line = lines[i], win = wins[i], mk = mks[i];
    const v = markL().trim();
    if (cfg.pageHold || !isTicker(i) || !hasInter(i) || !v || line.classList.contains('is-empty')) {
      if (line.classList.contains('is-over')) { line.classList.remove('is-over'); paint(i, false); }
      return;
    }
    paint(i, false);                                        // 判定は必ずマーカー込みの状態で
    const over = win.scrollWidth > win.clientWidth + 1;
    line.classList.toggle('is-over', over);
    if (!over) return;
    if (mk.dataset.text !== v) { mk.textContent = v; mk.dataset.text = v; }
    line.style.setProperty('--mkw', (mk.offsetWidth || 0) + 'px');
    paint(i, true);                                         // 本文から '<<' を外し，左端のマーカーへ渡す
  }

  // ---- 声の大きさ（認識中の行だけ．確定済みの行は動かさない） ----
  let loudTimer = null, lastLv = 0;
  function setLoud(v) {
    lastLv = Number(v) || 0;
    const line = lines[0], live = !!cfg.loudReact && hasInter(0) && !line.classList.contains('is-empty');
    line.classList.toggle('loud-live', live);
    line.style.setProperty('--lv', live ? Math.max(0, Math.min(1, Number(v) || 0)).toFixed(3) : '0');
    if (live) {
      // 拡大しても画面からはみ出さないよう，文字幅から拡大率の上限を決める（offsetWidth は transform の影響を受けない）
      const max = parseFloat(getComputedStyle(stage).getPropertyValue('--lvmax')) || .35;
      const w = Math.max(1, (txts[0] || line).offsetWidth);
      line.style.setProperty('--lvfit', Math.max(0, Math.min(max, stage.clientWidth * .98 / w - 1)).toFixed(3));
    }
    clearTimeout(loudTimer);
    if (live && v > 0) loudTimer = setTimeout(() => setLoud(0), 700);    // level が途絶えたら元の大きさへ
  }

  function render(i, animate) {
    const line = lines[i], txt = txts[i];
    const plain = plainOf(i);
    // 内容が同じなら DOM を触らない（OBS 定期同期の再送で再描画・アニメが起きないように）．
    // ただし窓幅が変わっている可能性があるので，左マーカーの判定だけはやり直す．フェード中は消去を中断して再表示する
    if (!animate && plain === (txt.dataset.full || '') && line.classList.contains('is-empty') === !plain && !line.classList.contains('fade-out')) { updatePin(i); return; }
    line.classList.remove('fade-out');
    txt.dataset.full = plain;
    if (!plain) {
      txt.innerHTML = ''; txt.dataset.text = '';
      line.classList.add('is-empty');
      line.classList.remove('is-over');
      return;
    }
    line.classList.remove('is-empty');
    paint(i, false);
    updatePin(i);
    if (animate) {
      line.classList.remove('animate'); void line.offsetWidth; line.classList.add('animate');
    }
  }

  // Page each language at its actual rendered width. Use Chromium's own line
  // breaking rules for spaces, punctuation and languages without spaces.
  const pages = lines.map(() => ({ queue: [], timer: null, clear: false }));
  const ruler = document.createElement('div');
  ruler.style.cssText = 'position:fixed;left:0;top:0;visibility:hidden;pointer-events:none;white-space:pre-wrap;overflow-wrap:anywhere;line-height:2;overflow:hidden';
  document.body.appendChild(ruler);
  const measure = document.createElement('canvas').getContext('2d');
  function firstLine(i, text, interim) {
    const style = getComputedStyle(lines[i]), box = getComputedStyle(txts[i]);
    const frame = getComputedStyle(stage);
    ruler.style.fontFamily = style.fontFamily;
    ruler.style.fontWeight = style.fontWeight;
    ruler.style.fontSize = style.fontSize;
    measure.font = style.fontWeight + ' ' + style.fontSize + ' ' + style.fontFamily;
    const marks = interim ? measure.measureText(markL() + markR()).width : 0;
    const inset = parseFloat(frame.paddingLeft) + parseFloat(frame.paddingRight)
      + parseFloat(box.paddingLeft) + parseFloat(box.paddingRight)
      + 2 * Number(cfg.lines[i].strokeWidth || 0) * 4 / 3 + marks + 3;
    ruler.style.width = Math.max(1, stage.clientWidth - inset) + 'px';
    ruler.textContent = text;
    if (ruler.offsetHeight <= Math.ceil(parseFloat(style.fontSize) * 2)) return text.length;
    const range = document.createRange();
    const topAt = index => {
      range.setStart(ruler.firstChild, index);
      range.setEnd(ruler.firstChild, index + 1);
      return range.getBoundingClientRect().top;
    };
    const top = topAt(0);
    let lo = 1, hi = text.length;
    while (lo < hi) {
      const mid = (lo + hi) >> 1;
      if (topAt(mid) < top + parseFloat(style.fontSize)) lo = mid + 1;
      else hi = mid;
    }
    return lo;
  }

  function paintPage(i, text, interim, animate) {
    state[i] = interim ? { text: '', interim: text } : { text, interim: '' };
    render(i, animate);
    if (!i) setLoud(lastLv);
  }
  function advance(i) {
    const p = pages[i], item = p.queue[0];
    if (!item) return;
    clearTimeout(p.timer);
    const rest = item.full.slice(item.start);
    const cut = firstLine(i, rest, item.interim);
    const part = rest.slice(0, cut).trimEnd();
    const next = item.full.length - rest.slice(cut).trimStart().length;
    const pending = next < item.full.length;
    const animate = item.animate && !isTicker(i) && part !== item.part;
    if (part !== item.part || (pending && !item.split)) {
      item.part = part;
      item.since = performance.now();
    }
    if (pending) item.split = true;
    paintPage(i, part, item.interim, animate);
    const hold = item.split ? cfg.pageHold : item.queued ? Math.min(900, cfg.pageHold) : 0;
    const wait = item.since + hold - performance.now();
    if (!pending && p.queue.length === 1 && !p.clear) return;
    p.timer = setTimeout(() => {
      if (pending) {
        item.start = next;
        item.part = null;
      } else p.queue.shift();
      if (p.queue.length) advance(i);
      else if (p.clear) clearPage(i, true);
    }, Math.max(0, wait));
  }

  function receive(i, msg) {
    const p = pages[i], full = ((msg.text || '') + (msg.interim || '')).trim();
    if (!full) {
      if (!msg.replace || !p.clear) clearPage(i, false);
      return;
    }
    if (!cfg.pageHold || !(cfg.lines[i].size > 0)) {
      clearTimeout(p.timer);
      paintPage(i, full, !!msg.interim, !isTicker(i) && !!msg.animate);
      return;
    }
    if (!p.queue.length) clearTimeout(p.timer);
    p.clear = false;
    const last = p.queue[p.queue.length - 1];
    const interim = !!msg.interim;
    if (last && last.phrase === msg.phrase && (msg.phrase != null || last.interim || last.full === full)) {
      if (last.full === full && last.interim === interim) return;
      // Preserve pages already read. If Chrome revised an earlier word,
      // resume from the beginning of the corrected word.
      if (last.start && !full.startsWith(last.full.slice(0, last.start))) {
        let n = 0;
        while (n < last.start && full[n] === last.full[n]) n++;
        last.start = full.slice(0, n).search(/\S*$/);
      }
      Object.assign(last, { full, interim, animate: msg.animate });
      if (p.queue.length > 1) return;
    } else {
      p.queue.push({ queued: !!last?.split || p.queue.length > 1, phrase: msg.phrase, full, interim, animate: msg.animate, start: 0 });
    }
    advance(i);
  }

  function clearPage(i, soft) {
    const p = pages[i];
    if (soft && p.queue.length) {
      p.clear = true;
      advance(i);
      return;
    }
    clearTimeout(p.timer);
    p.queue.length = 0;
    p.clear = false;
    if (soft) {
      lines[i].classList.add('fade-out');
      p.timer = setTimeout(() => paintPage(i, '', false, false), 360);
    } else paintPage(i, '', false, false);
  }

  function reflow(i) {
    const p = pages[i];
    if (!p.queue.length) {
      if (cfg.pageHold && cfg.lines[i].size > 0 && !lines[i].classList.contains('fade-out') && plainOf(i))
        receive(i, state[i]);
      else updatePin(i);
      return;
    }
    if (cfg.pageHold && cfg.lines[i].size > 0) advance(i);
    else {
      const latest = p.queue[p.queue.length - 1];
      const expired = p.clear;
      clearPage(i, false);
      if (!expired) paintPage(i, latest.full, latest.interim, false);
    }
  }

  function handle(msg) {
    if (!msg || typeof msg !== 'object') return;
    // OBS 経由（obs_data）では数値配列が失われるため，同梱された JSON 文字列を優先する
    if (typeof msg.json === 'string') { try { msg = JSON.parse(msg.json); } catch (e) {} }
    switch (msg.type) {
      case 'config': applyConfig(msg.config, { persist: true }); break;
      case 'text': {
        const i = msg.slot | 0; if (i < 0 || i > 3) return;
        receive(i, msg);
        break;
      }
      case 'clear': {
        // slots が空配列（旧経路で数値配列が落ちた場合）や未指定なら全行
        let slots = Array.isArray(msg.slots) ? msg.slots.map(Number).filter(i => i >= 0 && i <= 3) : [];
        if (typeof msg.slotList === 'string') slots = msg.slotList.split(',').map(Number).filter(i => i >= 0 && i <= 3);
        if (!slots.length) slots = [0, 1, 2, 3];
        slots.forEach(i => clearPage(i, msg.soft));
        setLoud(lastLv);
        break;
      }
      case 'level': if (cfg.loudReact) setLoud(msg.v); break;
      case 'previewMode': previewMode = msg.mode || 'auto'; applyBackground(); break;
      case 'ping': reply({ type: 'pong', inOBS }); break;
    }
  }

  // ---- 受信経路 ---------------------------------------------------------
  let bc = null;
  try { bc = new BroadcastChannel('jimakuChan'); bc.onmessage = e => handle(e.data); } catch (e) {}
  function reply(m) { try { bc && bc.postMessage(m); } catch (e) {} }

  window.addEventListener('jimakuChan', e => { gotAny(); handle(e.detail); });      // OBS ブラウザソース
  document.addEventListener('jimakuChan', e => { gotAny(); handle(e.detail); });
  window.addEventListener('message', e => {
    if (!(e.data && e.data.jimakuChan)) return;
    if (e.source !== window.parent && e.source !== window.opener) return;   // 親フレーム／開いた元だけ受け付ける
    handle(e.data.jimakuChan);
  });

  // URL の cfg（base64url JSON）で初期スタイル
  // URL の cfg（ソース追加時点のスナップショット）と，最後に受信して保存した設定のうち新しい方を使う
  // （OBS でブラウザソースを再読み込みしても最新の設定で表示されるように）
  const cfgParam = params.get('cfg');
  let urlCfg = null, savedCfg = null;
  if (cfgParam) {
    try { urlCfg = JSON.parse(decodeURIComponent(escape(atob(cfgParam.replace(/-/g, '+').replace(/_/g, '/'))))); }
    catch (e) { console.warn('cfg parse error', e); }
  }
  try { const saved = localStorage.getItem(STORE_KEY); savedCfg = saved ? JSON.parse(saved) : null; } catch (e) {}
  if (urlCfg && savedCfg) applyConfig((Number(savedCfg.ts) || 0) > (Number(urlCfg.ts) || 0) ? savedCfg : urlCfg);
  else applyConfig(urlCfg || savedCfg || null);

  // OBS 内で何も受信していない間は小さく待機表示（ページが読めているかの確認用）．最初のメッセージで消える
  let waitEl = null;
  // If Chrome exits unexpectedly, remove the last spoken phrase.
  if (inOBS && !isPreview) {
    let watchdog;
    window.addEventListener('jimakuChan', () => {
      clearTimeout(watchdog);
      watchdog = setTimeout(() => handle({type:'clear',slots:[0,1,2,3]}), 14000);
    });
  }
  function gotAny() { if (waitEl) { waitEl.remove(); waitEl = null; } }
  // 初期表示（何も受信していない間）
  if (params.get('demo') === '1') {
    state[0].text = params.get('t0') || '音声認識字幕ちゃん v2';
    render(0, true);
  }
  // プレビュー iframe 内クリック → 親へ通知（表示モードのトグル用）
  if (isPreview) document.addEventListener('click', () => { try { window.parent.postMessage({ jimakuChanEvent: 'click' }, '*'); } catch (e) {} });
  // ホストに設定を要求（同一ブラウザ内）
  reply({ type: 'hello', inOBS, preview: isPreview });

  const reflowAll = () => lines.forEach((_, i) => reflow(i));
  window.addEventListener('resize', reflowAll);
  document.fonts.addEventListener('loadingdone', reflowAll);

  window.jimakuOverlay = { handle, applyConfig, getConfig: () => cfg };
})();
