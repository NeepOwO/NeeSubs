"""Exercise the bundled controller and overlay without a microphone or external requests."""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import threading
from playwright.sync_api import sync_playwright

root = Path(__file__).resolve().parents[1] / "src" / "jimaku"
events = []
overlay_attached = False
offline = False


class Handler(SimpleHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_POST(self):
        assert self.path == "/event"
        events.append(json.loads(self.rfile.read(int(self.headers["Content-Length"]))))
        self.send_response(503 if offline else 200 if overlay_attached else 202)
        self.end_headers()


http = ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, directory=root))
threading.Thread(target=http.serve_forever, daemon=True).start()
url = "http://127.0.0.1:%s/" % http.server_port
with sync_playwright() as pw:
    browser = pw.chromium.launch(channel="chrome", headless=True, args=["--use-fake-device-for-media-stream","--use-fake-ui-for-media-stream"])
    ctx = browser.new_context(viewport={"width":1120,"height":900})
    ctx.route("**/*", lambda route: route.continue_() if route.request.url.startswith(url) else route.abort())
    errors = []
    page = ctx.new_page()
    page.on("pageerror", lambda exc: errors.append(str(exc)))
    page.add_init_script("""
        window.SpeechRecognition = class {
          start(track) { window.mockRecognizer = this; window.mockTrack = track; this.onstart(); }
          abort() {}
          stop() {}
        };
        navigator.mediaDevices.enumerateDevices = async () => [
          {kind:'audioinput',label:'Physical Mic',deviceId:'physical'},
          {kind:'audioinput',label:'OBS Virtual Mic (VB-Audio Virtual Cable)',deviceId:'fake-cable'}
        ];
        const fakeCapture = navigator.mediaDevices.getUserMedia.bind(navigator.mediaDevices);
        navigator.mediaDevices.getUserMedia = async options => {
          window.requestedInput = options.audio.deviceId?.exact;
          return fakeCapture({audio:true});
        };
    """)
    page.goto(url)
    page.set_default_timeout(4500)
    page.wait_for_function("window.mockRecognizer && window.mockTrack", timeout=9000)
    assert page.evaluate("window.requestedInput") == "fake-cable"
    assert page.locator("#micSelect").input_value() == "fake-cable"
    assert "предпросмотр" in page.locator("#pillObs").inner_text()
    overlay_attached = True
    page.evaluate("window.scrollTo(0,0)")
    page.locator("#btnStop").click(timeout=10000)
    assert not errors, errors
    assert page.locator('[data-bind="recog"]').input_value() == "ru-RU"
    for i, lang in enumerate(["en", "de", "ja"]):
        page.locator('[data-bind="trans.%s"]' % i).select_option(lang)
    page.locator("#nativeTest").click()
    page.wait_for_timeout(900)
    assert not errors, errors
    assert {e["slot"] for e in events if e["type"]=="text" and e["text"]} == {0,1,2,3}, events
    assert page.locator("#pillObs").inner_text().endswith("✓")
    Path("build_tests").mkdir(exist_ok=True)
    page.screenshot(path="build_tests/captions.png")
    overlay = ctx.new_page()
    overlay.on("pageerror",lambda exc: errors.append(str(exc)))
    overlay.goto(url+"overlay.html?transparent=1")
    for e in list(events):
        overlay.evaluate("msg=>window.dispatchEvent(new CustomEvent('jimakuChan',{detail:msg}))", e)
    overlay.wait_for_timeout(400)
    for i, lang in enumerate(["ru-RU","en","de","ja"]):
        assert lang in overlay.locator("#line%s"%i).inner_text(), overlay.locator("#stage").inner_text()
    page.locator('[data-tab="look"]').click()
    assert page.locator('[data-pane="look"]').is_visible()
    assert page.locator('#pageHold').input_value() == "1500"
    page.locator('#pageHold').fill("2000")
    assert page.evaluate("jimakuApp.displayConfig().pageHold") == 2000
    page.wait_for_function("""() => {
      const store = JSON.parse(localStorage.jimakuChan_v2_presets);
      return store.presets[store.current].settings.pageHold === 2000;
    }""")
    page.evaluate("""() => {
      const state = JSON.parse(localStorage.jimakuChan_v2_ui);
      delete state.vmicStartupV1;
      state.micDeviceId = 'physical';
      localStorage.jimakuChan_v2_ui = JSON.stringify(state);
      const old = JSON.parse(localStorage.jimakuChan_v2_presets);
      old.presets[old.current].settings.autoStart = false;
      localStorage.jimakuChan_v2_presets = JSON.stringify(old);
    }""")
    page.reload()
    page.wait_for_timeout(300)
    assert page.evaluate("jimakuApp.S.pageHold") == 2000
    assert page.evaluate("jimakuApp.S.trans") == ["en","de","ja"]
    page.locator('[data-tab="basic"]').click()
    page.evaluate("""() => {
      const translator = jimakuApp.engine.translator;
      Object.defineProperty(translator, 'liveVia', {value:'chrome'});
      translator.translateLive = async (text, src, targets) =>
        targets.map((lang, slot) => ({slot,lang,ok:true,via:'chrome',
          text: (text === 'Да' ? ['Yes','Ja','はい'] : ["I don't know",'Keine Ahnung','知らない'])[slot]}));
      jimakuApp.engine.translator.translateAll = async (text, src, targets) =>
        targets.map((lang, slot) => ({slot,lang,ok:true,via:'chrome',text:lang+' '+text}));
    }""")
    # Old profile should start without a click or manual device selection.
    page.wait_for_function("window.mockRecognizer && window.mockTrack", timeout=9000)
    assert page.evaluate("window.requestedInput") == "fake-cable"
    for phrase, expected in [("Да", ["Yes", "Ja", "はい"]), ("Я не знаю", ["I don't know", "Keine Ahnung", "知らない"])]:
        page.evaluate("text => mockRecognizer.onresult({resultIndex:0,results:[[{transcript:text}]]})", phrase)
        page.wait_for_function("words => words.every((word,i) => jimakuApp.engine.shown[i+1].interim === word)", arg=expected)
        page.wait_for_timeout(300)
        assert all(any(e.get("slot")==i and e.get("interim")==word for e in events) for i,word in enumerate(expected,1))
    print("PASS: complete short live translations in three languages")
    page.evaluate("mockRecognizer.onresult({resultIndex:0,results:[[{transcript:'тест'}]]})")
    page.wait_for_timeout(350)
    assert any(e.get("interim")=="тест" for e in events)
    page.evaluate("mockRecognizer.onresult({resultIndex:0,results:[Object.assign([{transcript:'готово',confidence:1}],{isFinal:true})]})")
    page.wait_for_timeout(600)
    assert {e["slot"] for e in events if 'готово' in e.get("text","")} == {0,1,2,3}
    page.evaluate("""() => {
      const {translator, recognizer} = jimakuApp.engine;
      const translate = translator.translateAll;
      translator.translateAll = async (...args) => {
        if (args[0] === 'Первый') await new Promise(resolve => setTimeout(resolve, 180));
        return translate(...args);
      };
      for (const text of ['Первый', 'Второй']) {
        recognizer.dispatchEvent(new CustomEvent('final', {detail:{text}}));
      }
    }""")
    page.wait_for_function("jimakuApp.engine.shown[1].text === 'en Первый'")
    page.wait_for_function("jimakuApp.engine.shown[1].text === 'en Второй'")
    print("PASS: delayed translations appear in speech order")
    for mode in ["restart", "continuous"]:
        result = page.evaluate("""async mode => {
          const r = new JimakuRecognizer({mode, shortPause: 30});
          const finals = [];
          r.addEventListener('final', e => finals.push(e.detail.text));
          await r.start();
          const source = window.mockRecognizer;
          source.stop = () => { throw new Error('early stop'); };
          const first = [{transcript:'Я'}];
          source.onresult({resultIndex:0,results:[first]});
          await new Promise(resolve => setTimeout(resolve,100));
          source.onresult({resultIndex:1,results:[first,[{transcript:' не знаю'}]]});
          await new Promise(resolve => setTimeout(resolve,100));
          source.onresult({resultIndex:0,results:[Object.assign([{transcript:'Я не знаю ответа'}],{isFinal:true})]});
          r.stop();
          return finals;
        }""", mode)
        assert result == ["Я", "Я не знаю", "Я не знаю ответа"], (mode,result)
    print("PASS: pause, full revised phrase and final correction in both modes")
    page.evaluate("window.scrollTo(0,0)")
    page.locator("#btnStop").click(timeout=10000)
    page.wait_for_timeout(400)
    assert any(e.get("type")=="clear" and len(e.get("slots",[]))==4 for e in events[-6:])
    assert not errors, errors
    page.locator('[data-bind="autoStart"]').uncheck(force=True)
    page.reload()
    page.wait_for_timeout(800)
    assert not page.evaluate("jimakuApp.engine.running || !!window.requestedInput")
    page.locator('[data-bind="autoStart"]').check(force=True)
    page.add_init_script("""
        window.inputs = [];
        const fake = navigator.mediaDevices.getUserMedia.bind(navigator.mediaDevices);
        navigator.mediaDevices.getUserMedia = async options => {
          window.inputs.push(options.audio.deviceId?.exact || 'permission');
          return fake(options);
        };
        navigator.mediaDevices.enumerateDevices = async () => {
          if (location.search === '?missing') return [{kind:'audioinput',label:'Physical Mic',deviceId:'physical'}];
          return window.inputs.length ? [{kind:'audioinput',label:'CABLE Output (VB-Audio Virtual Cable)',deviceId:'new-id'}] :
            [{kind:'audioinput',label:'',deviceId:''}];
        };
    """)
    page.reload()
    page.wait_for_function("window.mockRecognizer && window.mockTrack", timeout=9000)
    assert page.evaluate("window.inputs") == ["permission","new-id"]
    page.evaluate("window.startTrack = mockTrack")
    offline = True
    page.evaluate("window.dispatchEvent(new Event('vmic-sync'))")
    page.wait_for_function("document.querySelector('#pillObs').classList.contains('err')")
    assert page.evaluate("jimakuApp.engine.running && mockTrack === startTrack")
    offline = False
    page.evaluate("window.dispatchEvent(new Event('vmic-sync'))")
    page.wait_for_function("document.querySelector('#pillObs').classList.contains('on')")
    assert page.evaluate("mockTrack === startTrack")
    offline = True
    page.evaluate("window.dispatchEvent(new Event('vmic-sync'))")
    page.wait_for_function("!jimakuApp.engine.running",timeout=15000)
    offline = False
    page.evaluate("window.dispatchEvent(new Event('vmic-sync'))")
    page.wait_for_function("mockTrack !== startTrack && jimakuApp.engine.running",timeout=9000)
    page.evaluate("""() => {
      window.startTrack = mockTrack;
      navigator.mediaDevices.enumerateDevices = async () => [
        {kind:'audioinput',label:'CABLE Output (VB-Audio Virtual Cable)',deviceId:'returned'}];
      jimakuApp.engine.mic.track.dispatchEvent(new Event('ended'));
    }""")
    page.wait_for_function("mockTrack !== startTrack && window.inputs.at(-1)==='returned'", timeout=9000)
    assert page.evaluate("window.inputs") == ["permission", "new-id", "new-id", "returned"]
    print("PASS: transient failure, reconnect and cable replug without reload")
    page.evaluate("window.scrollTo(0,0)")
    page.locator("#btnStop").click(timeout=10000)
    page.evaluate("window.dispatchEvent(new Event('vmic-disconnected')); window.dispatchEvent(new Event('vmic-ready'))")
    page.wait_for_timeout(2800)
    assert not page.evaluate("jimakuApp.engine.running")
    page.goto(url+"?missing")
    page.wait_for_function("jimakuApp.engine.micOpenGen > 0 && !jimakuApp.engine.running",timeout=6000)
    assert page.evaluate("window.inputs.length===0 && !window.mockRecognizer")
    page.evaluate("""() => {
      navigator.mediaDevices.enumerateDevices = async () => [
        {kind:'audioinput',label:'CABLE Output (VB-Audio Virtual Cable)',deviceId:'late-cable'}];
    }""")
    page.wait_for_function("window.mockRecognizer && window.inputs[0] === 'late-cable'", timeout=9500)
    page.evaluate("jimakuApp.stopEngine(true)")
    assert not errors, errors
    print("PASS: permission, standard VB-CABLE name, no fallback to physical mic")
    print("PASS: autostart, old profile migration, virtual cable selection, opt-out")
    print("PASS: mock capture, interim, final, clear")
    print("PASS: Russian, three translations, overlay event forwarding, appearance, presets")
    browser.close()
http.shutdown()
