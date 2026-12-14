"""Test the actual caption overlay with deterministic browser timers."""
from pathlib import Path
from playwright.sync_api import sync_playwright

url = (Path(__file__).resolve().parents[1] / "src/jimaku/overlay.html").as_uri()
with sync_playwright() as pw:
    browser = pw.chromium.launch(channel="chrome", headless=True)
    page = browser.new_page(viewport={"width": 345, "height": 500})
    page.route("https://**/*", lambda route: route.abort())
    errors = []
    page.on("pageerror", lambda exc: errors.append(str(exc)))
    page.clock.install()
    page.goto(url)
    page.clock.pause_at(page.evaluate("Date.now() + 500"))
    page.evaluate("""() => {
      window.send = jimakuOverlay.handle;
      window.config = pageHold => send({type:'config',config:{pageHold, theme:'box',
        lines:Array.from({length:4},()=>({size:18,font:'Arial',strokeWidth:2}))}});
      config(1500);
    }""")

    def send(**values):
        page.evaluate("m => send(m)", values)

    def shown(slot=1):
        el = page.locator(f"#line{slot} .txt")
        assert el.evaluate("e => e.offsetWidth <= e.closest('.line').clientWidth")
        return el.text_content()

    text = "Первое слово второе слово третье слово завершает эту фразу"
    send(type="text", slot=1, phrase=1, text=text)
    first = shown()
    assert first and text.startswith(first + " "), first
    page.clock.run_for(1100)
    send(type="text", slot=1, phrase=1, text=text, replace=True)
    send(type="text", slot=2, phrase=1, text="Yes")
    assert shown(2) == "Yes"
    page.clock.run_for(399)
    assert shown() == first
    send(type="text", slot=1, phrase=2, text="Далее")
    parts = [first]
    for _ in range(10):
        page.clock.run_for(1500)
        if shown() == "Далее":
            break
        parts.append(shown())
    assert " ".join(parts) == text and shown() == "Далее", parts
    print("PASS: width, word breaks, hold time, heartbeat, next phrase and independent languages")

    send(type="clear")
    send(type="text", slot=1, phrase=3, interim=text)
    first = shown()[4:-3].strip()
    page.clock.run_for(1500)
    final = text + " полностью"
    send(type="text", slot=1, phrase=3, text=final)
    assert final.startswith(first + " " + shown()), (first,shown())
    send(type="clear", soft=True)
    send(type="text", slot=1, text="", replace=True)
    parts = [first]
    for _ in range(12):
        if page.locator('#line1.fade-out').count():
            page.clock.run_for(400)
        if not shown():
            break
        parts.append(shown())
        page.clock.run_for(1500)
    assert " ".join(parts) == final and not shown(), parts
    print("PASS: live to final continuation, delayed expiry")

    for sample in ["日本語を空白なしで表示する字幕の続きです。", "🚀" * 24, "abcdefgh" * 7]:
        send(type="text", slot=1, text=sample)
        pieces = []
        for _ in range(15):
            pieces.append(shown())
            if "".join(pieces) == sample:
                break
            page.clock.run_for(1500)
        assert "".join(pieces) == sample and len(pieces)>1, pieces
        send(type="clear")
        page.clock.run_for(1800)
        assert not shown()
    page.evaluate("config(0)")
    send(type="text", slot=1, text=text)
    assert page.locator("#line1 .txt").text_content() == text
    page.evaluate("config(1500)")
    assert text.startswith(shown() + " ")
    page.set_viewport_size({"width": 1400, "height": 500})
    page.evaluate("window.dispatchEvent(new Event('resize'))")
    page.clock.run_for(1800)
    assert shown() == text
    assert not errors, errors
    print("PASS: Japanese, emoji, long words, hard stop and opt-out")
    browser.close()
