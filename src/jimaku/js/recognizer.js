/*
 * jimakuChan v2 – 音声認識エンジン（Web Speech API / デュアルインスタンス）
 *
 * mode 'restart'（既定・v1 方式）: continuous=false を 2 インスタンスで交互に回し，確定のたびに次を先行起動．
 *   文末の確定が速く，字幕がテンポよく出る（2026-08-17 に既定へ）．
 * mode 'continuous'（オプション）: continuous=true の 1 セッションを回し続ける．文の区切りは Chrome の
 *   エンドポイント検出に任せつつ，shortPause ms 途中結果が止まったら「仮確定」して字幕・翻訳を先に出す．
 *   セッションが途切れないので次の文の頭が切れないが，文末の確定は遅め．
 *
 * イベント（EventTarget）：
 *   'interim'  detail:{ text }                    途中結果（確定分は含まない）
 *   'final'    detail:{ text, confidence }         確定結果
 *   'state'    detail:{ running:boolean, listening:boolean }
 *   'error'    detail:{ error, fatal:boolean, message }
 *   'fallback' detail:{ from:'local', to:'cloud' } オンデバイス→クラウドへ自動切替
 *   'recovered' detail:{ reason, count }          ウォッチドッグが止まった認識を作り直した
 *   'trackrejected' detail:{ track }              処理後 track（fallbackTrack ではない方）を start(track) が拒否した → fallbackTrack（生の track）で続ける
 *   'trackunsupported' detail:{ reason }          start(audioTrack) が使えない（以後は start() で既定マイクを使う．1 回だけ発火）
 *                                                reason: 'error'＝例外（未対応の Chrome）／'stalled'＝例外は出ないが認識が始まらず作り直しが続いた
 *   'noresult' detail:{}                          発話は検出されているのに 20 秒間 onresult が 1 件も来ない（結果が来るまで再発火しない）
 */
(function (global) {
  'use strict';

  const SR = global.SpeechRecognition || global.webkitSpeechRecognition;

  class Recognizer extends EventTarget {
    constructor(opts = {}) {
      super();
      this.lang = opts.lang || 'ja';
      this.processLocally = !!opts.processLocally;
      this.phrases = opts.phrases || [];        // [{phrase, boost}]
      this.shortPause = opts.shortPause || 0;   // ms, 0=無効
      this.mode = opts.mode || 'restart';       // 'restart'（既定）| 'continuous'
      this.audioTrack = opts.audioTrack || null; // MediaStreamTrack（マイク選択．null なら Chrome の既定マイク）
      this.fallbackTrack = opts.fallbackTrack || null; // audioTrack が拒否されたときに試す生の track（音声処理を使うとき）
      this.noStallFallback = !!opts.noStallFallback;  // true：結果が来なくても start()（既定マイク）へ下げない（タブの音声．無音の時間が長く，既定マイクでは意味がない）
      this._trackSupported = null;               // start(track) 対応可否（null=未判定）
      this._soft = null;
      this.supported = !!SR;
      this._instances = [];
      this._states = ['stopped', 'stopped'];
      this._active = 0;
      this._wantRunning = false;
      this._pauseTimer = null;
      this._restartTimer = null;
      this._errorCount = 0;
      this._localOK = null;                      // オンデバイス利用可否キャッシュ
      this._lastInterim = '';
      this._lastEvent = 0;                       // 最後に認識側から何かイベントが届いた時刻（ウォッチドッグ用）
      this._startingSince = [0, 0];              // 'starting' になった時刻
      this._watchdog = null;
      this.recoveries = 0;                       // ウォッチドッグが復旧させた回数
      this._noResultTimer = null;                // 音は来ているのに結果が来ない検出用
      this._noResultFired = false;               // 'noresult' 発火後は結果が来るまで再発火しない
      this._trackStalls = 0;                     // start(track) 使用中に，結果が来ないまま作り直した回数（連続）
    }

    get running() { return this._wantRunning; }
    get listening() { return this._states.some(s => s === 'running'); }

    /** オンデバイス認識の可否 ('available'|'downloadable'|'downloading'|'unavailable'|'unknown') */
    static async localAvailability(lang) {
      if (!SR || typeof SR.available !== 'function') return 'unknown';
      try { return await SR.available({ langs: [lang], processLocally: true }); }
      catch (e) { return 'unknown'; }
    }
    /** 認識言語＋en-US を取得（ja のみ入れると結果が返らないことがあるため）．失敗時は 1 言語ずつ */
    static async installLocal(lang, withEn = true) {
      if (!SR || typeof SR.install !== 'function') return false;
      const langs = (withEn && !/^en/i.test(lang)) ? [lang, 'en-US'] : [lang];
      try { return await SR.install({ langs, processLocally: true }); }
      catch (e) {
        let ok = true;
        for (const l of langs) {
          try { if (!(await SR.install({ langs: [l], processLocally: true }))) ok = false; } catch (e2) { ok = false; }
        }
        return ok;
      }
    }

    configure(opts = {}) {
      Object.assign(this, opts);
      if (this._wantRunning) this.restart();
    }

    async start() {
      if (!this.supported) {
        this._emit('error', { error: 'unsupported', fatal: true, message: 'このブラウザは音声認識に対応していません（Google Chrome を使ってください）' });
        return;
      }
      this._wantRunning = true;
      this._errorCount = 0;
      this._trackStalls = 0;
      this._clearNoResult();
      if (this.processLocally) {
        const a = await Recognizer.localAvailability(this.lang);
        this._localOK = (a === 'available');
        if (!this._localOK) {
          this._emit('fallback', { from: 'local', to: 'cloud', reason: a });
        }
      }
      if (!this._wantRunning) return;
      this._build();
      this._startInstance(0);
      this._emitState();
      this._startWatchdog();
    }

    stop() {
      this._wantRunning = false;
      clearTimeout(this._restartAfterConfig);
      clearTimeout(this._pauseTimer); clearTimeout(this._restartTimer);
      clearInterval(this._watchdog); this._watchdog = null;
      clearTimeout(this._noResultTimer); this._noResultTimer = null;
      this._instances.forEach((r, i) => { try { r.abort(); } catch (e) {} this._states[i] = 'stopped'; });
      this._emitState();
    }

    restart() { this.stop(); this._restartAfterConfig = setTimeout(() => this.start(), 120); }

    // ---- 内部 ------------------------------------------------------------
    _emit(type, detail) { this.dispatchEvent(new CustomEvent(type, { detail })); }
    _emitState() { this._emit('state', { running: this._wantRunning, listening: this.listening }); }

    /**
     * ウォッチドッグ：Chrome の認識セッションが黙って止まる（onstart も onend も来ない）と，
     * 状態が 'starting'/'running' のまま固まって二度と再起動されない．定期的に見張り，
     * 一定時間イベントが無ければインスタンスを作り直して再開する．
     */
    _startWatchdog() {
      clearInterval(this._watchdog);
      this._lastEvent = Date.now();
      this._watchdog = setInterval(() => {
        if (!this._wantRunning) return;
        const now = Date.now();
        const stuckStarting = this._states.some((s, k) => s === 'starting' && now - this._startingSince[k] > 8000);
        // 文ごとに再起動：無音でも数秒おきに no-speech → onend が来るので 30 秒無反応なら異常．
        // 連続モード：無音のあいだセッションが黙っていることがあるので長めに待つ．
        const silentLimit = this.mode === 'continuous' ? 90000 : 30000;
        const noEvents = now - this._lastEvent > silentLimit;
        const allStopped = this._states.every(s => s === 'stopped') && now - this._lastEvent > 5000;
        if (stuckStarting || noEvents || allStopped) {
          this.recoveries++;
          console.warn('[recog] watchdog: 認識が止まっているので作り直します', { states: this._states.slice(), idle: now - this._lastEvent });
          this._emit('recovered', { reason: stuckStarting ? 'stuck-starting' : noEvents ? 'no-events' : 'all-stopped', count: this.recoveries });
          clearTimeout(this._pauseTimer); clearTimeout(this._restartTimer);
          this._soft = null; this._lastInterim = '';
          this._lastEvent = now;
          // 連続モードの無音は正常でも no-events になりうるので数えない
          if (!(noEvents && !stuckStarting && this.mode === 'continuous')) this._onTrackStall();
          this._build();
          this._startInstance(0);
          this._emitState();
        }
      }, 3000);
    }

    /**
     * start(track) が例外を出さずに黙って動かない環境がある（Issue #14：Win11 Chrome，start() なら動く）．
     * track 使用中に結果が来ないまま作り直しが 2 回続いたら 1 段下げる：処理後 track → 生 track → start()．
     */
    _onTrackStall() {
      if (!this.audioTrack || this._trackSupported === false || this.noStallFallback) return;
      if (++this._trackStalls < 2) return;
      this._trackStalls = 0;
      const fb = this.fallbackTrack;
      if (fb && fb !== this.audioTrack && fb.readyState !== 'ended') {
        console.warn('[recog] start(track) で認識が始まらないので，音声処理を通さない track に切り替えます');
        this.audioTrack = fb;
        this._emit('trackrejected', { track: null, reason: 'stalled' });
        return;
      }
      console.warn('[recog] start(track) で認識が始まらないので，start()（Chrome の既定マイク）に切り替えます');
      this._trackSupported = false;
      this._emit('trackunsupported', { reason: 'stalled' });
    }

    /** 発話を検出したら 20 秒タイマー（BGM だけで誤警告しないよう soundstart では張らない）を張る（既に張っていれば何もしない／発火済みなら結果が来るまで張らない） */
    _armNoResult() {
      if (this._noResultTimer || this._noResultFired || !this._wantRunning) return;
      this._noResultTimer = setTimeout(() => {
        this._noResultTimer = null;
        if (!this._wantRunning) return;
        this._noResultFired = true;
        this._emit('noresult', {});
      }, 20000);
    }
    _clearNoResult() { clearTimeout(this._noResultTimer); this._noResultTimer = null; this._noResultFired = false; }

    _build() {
      this._soft = null;
      this._lastInterim = '';
      this._instances.forEach(r => { try { r.abort(); } catch (e) {} });
      this._instances = [new SR(), new SR()];
      this._states = ['stopped', 'stopped'];
      this._active = 0;
      this._instances.forEach((rec, i) => this._setup(rec, i));
    }

    _setup(rec, i) {
      rec.lang = this.lang;
      rec.interimResults = true;
      rec.continuous = (this.mode === 'continuous');
      rec.maxAlternatives = 1;
      const useLocal = this.processLocally && this._localOK;
      if (useLocal) { try { rec.processLocally = true; } catch (e) {} }
      if (useLocal && this.phrases.length && 'SpeechRecognitionPhrase' in global) {
        try {
          const objs = this.phrases.map(p => new SpeechRecognitionPhrase(p.phrase, p.boost));
          try { rec.phrases = objs; } catch (e) { if (rec.phrases && rec.phrases.push) objs.forEach(o => rec.phrases.push(o)); }
        } catch (e) { console.warn('[recog] phrases 設定失敗', e); }
      }

      // 作り直した後に古いインスタンスから遅れて届くイベントは無視する（新しい方の状態を壊さないため）
      const live = () => this._instances[i] === rec;
      const touch = () => { if (live()) this._lastEvent = Date.now(); };
      rec.onaudiostart = touch;
      rec.onspeechstart = () => { if (live()) this._armNoResult(); };
      rec.onstart = () => { if (!live()) return; touch(); this._states[i] = 'running'; this._errorCount = 0; this._emitState(); };
      rec.onend = () => {
        if (!live()) return;
        touch();
        this._states[i] = 'stopped';
        this._emitState();
        if (!this._wantRunning) return;
        if (i === this._active) {
          clearTimeout(this._pauseTimer);
          this._commitPending();
          this._soft = null;
        }
        // どちらも止まっていれば再起動（空白を最小に）
        if (!this._states.some(s => s !== 'stopped')) {
          clearTimeout(this._restartTimer);
          this._restartTimer = setTimeout(() => this._startInstance(i), this.mode === 'continuous' ? 10 : 60);
        }
      };
      rec.onerror = (ev) => {
        if (!live()) return;
        touch();
        this._states[i] = 'stopped';
        const err = ev.error;
        if (err === 'not-allowed' || err === 'service-not-allowed') {
          this._wantRunning = false;
          this._emit('error', { error: err, fatal: true, message: 'マイクの使用が許可されていません．アドレスバーのマイクアイコンから許可してください．' });
          this._emitState();
          return;
        }
        if (err === 'aborted' || err === 'no-speech') return; // 通常運転
        if (err === 'language-not-supported' || err === 'phrases-not-supported') {
          if (this.processLocally || this.phrases.length) {
            this.processLocally = false; this.phrases = []; this._localOK = false;
            this._emit('fallback', { from: 'local', to: 'cloud', reason: err });
            this.restart();
            return;
          }
          // クラウド認識でも未対応：再起動しても直らないので止めて利用者に伝える
          this._wantRunning = false;
          clearTimeout(this._pauseTimer); clearTimeout(this._restartTimer);
          this._instances.forEach((r2, k) => { try { r2.abort(); } catch (e2) {} this._states[k] = 'stopped'; });
          this._emit('error', { error: err, fatal: true, message: err + ': ' + this.lang });
          this._emitState();
          return;
        }
        this._errorCount++;
        this._emit('error', { error: err, fatal: false, message: err });
        if (err === 'network' && this._errorCount > 3) {
          // 連続ネットワークエラー：少し待って再試行
          clearTimeout(this._restartTimer);
          this._restartTimer = setTimeout(() => { if (this._wantRunning) this._startInstance(i); }, 3000);
        }
      };
      rec.onresult = (ev) => { if (!live()) return; touch(); this._trackStalls = 0; this._clearNoResult(); this._onResult(ev, i); };
    }

    _startInstance(i) {
      if (!this._wantRunning) return;
      if (this._states[i] !== 'stopped') return;
      try {
        this._states[i] = 'starting';
        this._startingSince[i] = Date.now();
        this._startWithTrack(this._instances[i]);
        this._active = i;
      } catch (e) {
        this._states[i] = 'stopped';
        // 既に起動中などの例外：少し待って再試行
        clearTimeout(this._restartTimer);
        this._restartTimer = setTimeout(() => this._startInstance(i), 200);
      }
    }

    /** audioTrack があれば start(track)．未対応（TypeError 等）と分かったら以後は start() で起動し直す */
    _startWithTrack(rec) {
      const tr = this.audioTrack;
      if (tr && tr.readyState !== 'ended' && this._trackSupported !== false) {
        try { rec.start(tr); this._trackSupported = true; return; }
        catch (e) {
          if (!(e instanceof TypeError || e.name === 'TypeError' || e.name === 'NotSupportedError')) throw e;
          const fb = this.fallbackTrack;
          if (fb && fb !== tr && fb.readyState !== 'ended') {      // 処理後 track だけが拒否された：生の track で続ける
            try { rec.start(fb); this._trackSupported = true; this.audioTrack = fb; this._emit('trackrejected', { track: tr }); return; }
            catch (e2) { if (!(e2 instanceof TypeError || e2.name === 'TypeError' || e2.name === 'NotSupportedError')) throw e2; }
          }
          this._trackSupported = false;
          this._emit('trackunsupported', { reason: 'error' });
        }
      }
      if (tr || !this._wantRunning) return;
      rec.start();
    }

    // A pause can trigger translation, but must never stop audio capture.
    _commitPending() {
      const text = this._lastInterim;
      this._lastInterim = '';
      if (!text || text === this._soft || !this._wantRunning) return;
      this._soft = text;
      this._emit('final', { text, confidence: 0, soft: true });
    }

    _onResult(ev, i) {
      if (i !== this._active || !this._wantRunning) return;
      clearTimeout(this._pauseTimer);
      let finalText = '', interim = '', confidence = 0;
      // resultIndex marks the first change. Earlier interim segments still
      // belong to this utterance, while older final segments are history.
      for (let k = 0; k < ev.results.length; k++) {
        const r = ev.results[k];
        if (!r.isFinal) interim += r[0].transcript;
        else if (k >= ev.resultIndex) {
          finalText += r[0].transcript;
          confidence = r[0].confidence || confidence;
        }
      }
      finalText = finalText.trim();
      if (finalText) {
        const previous = this._soft;
        this._soft = null;
        this._lastInterim = '';
        if (finalText !== previous) {
          this._emit('final', { text: finalText, confidence, replace: !!previous });
        }
        if (this.mode !== 'continuous') {
          const next = (i + 1) % 2;
          if (this._states[next] === 'stopped') this._startInstance(next);
          return;
        }
      }
      const text = interim.trim();
      if (!text || text === this._soft) {
        this._lastInterim = '';
        return;
      }
      // Always retranslate the whole revised sentence, including its prefix.
      const replace = !!this._soft;
      this._soft = null;
      this._lastInterim = text;
      this._emit('interim', { text, replace });
      if (this.shortPause > 0) {
        this._pauseTimer = setTimeout(() => this._commitPending(), this.shortPause);
      }
    }
  }

  global.JimakuRecognizer = Recognizer;
})(typeof window !== 'undefined' ? window : globalThis);
