"""Optional browser regression test. Build index.html first."""

import os
from pathlib import Path
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]


def check(browser):
    page = browser.new_page(offline=True, viewport={"width": 1440, "height": 900})
    page.set_default_timeout(12000)
    errors = []
    requests = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.on("request", lambda r: requests.append(r.url) if r.url.startswith(("http:", "https:")) else None)
    page.on("dialog", lambda dialog: dialog.accept())
    # Exercise the file picker path without granting filesystem access.
    page.add_init_script("""{
        window.showSaveFilePicker = async options => ({
            name: options.suggestedName,
            createWritable: async () => ({
                write: async text => {window.saved = text},
                close: async () => {}
            })
        })
    }""")

    page.goto((ROOT / "build/index.html").as_uri())
    page.wait_for_function("document.querySelector('#items').length === 216")
    assert page.input_value("#lot") == "lot24"
    assert page.locator("#new").evaluate("el => getComputedStyle(el).backgroundColor") == "rgb(255, 218, 85)"

    def export(button="#save"):
        page.evaluate("window.saved = null")
        page.click(button)
        page.wait_for_function("!!window.saved")
        return page.evaluate("window.saved")

    assert export() == (ROOT / "Villa-Corsa.txt").read_text(encoding="utf8")
    page.click("#new")
    assert page.locator("#items option").count() == 0
    page.fill("#q", "prop_am_bed_king_02a")
    page.locator("#cards button").first.click()
    assert "Detailed shape" in page.inner_text("#asset")
    bed = export()
    page.check('#sizeBlock')
    assert 'Size block' in page.inner_text('#asset') and export()==bed
    page.uncheck('#sizeBlock')
    assert 'Detailed shape' in page.inner_text('#asset') and export()==bed
    page.uncheck("#photoFit")
    assert export() == bed
    page.check("#photoFit")
    page.click("#new")
    page.fill("#q", "prop_am_sofa_corner_02a")
    page.locator("#cards button").first.click()
    assert page.inner_text("#lampDirection") == "Front · 0°"
    page.click("#turn")
    page.keyboard.press("Control+d")
    assert page.inner_text("#lampDirection") == "Right · 90°"
    before = export()
    for mode in ["all", "off", "selected"]:
        page.keyboard.press("i")
        assert page.input_value("#itemArrows") == mode
        assert export() == before
    page.click("#lampFlip")
    assert page.inner_text("#lampDirection") == "Left · 270°"
    page.click("#new")
    page.fill("#gameTitle", "Test house")
    page.fill("#q", "prop_am_code_block_5x5")
    page.locator("#cards button").first.click()
    page.keyboard.press("Control+d")
    text = export()
    assert "name = Test house\n" in text
    pieces = [line.split("|") for line in text.splitlines() if line.startswith("piece|")]
    assert len(pieces) == 2
    assert abs(float(pieces[1][3]) - float(pieces[0][3]) - 5) < 0.001
    page.click("#undo")
    assert page.locator("#items option").count() == 1
    page.click("#new")
    page.click("#room")
    assert "piece|prop_am_code_block_" in export()
    page.click("#clone")
    assert page.input_value("#level") == "1"
    assert "3.100|" in export()
    # A scaled deck with duplicate filler should export as four standard slabs.
    def slab(scale):
        return f"piece|prop_am_code_block_5x5|Dark Floor Slab, 5 x 5 m|0|0|0|0|0|{scale}\n"

    sample = "name = Deck\nplan = lot24\nclear = 0\n" + slab(2) + slab(1) * 2
    page.set_input_files("#file", {"name": "Deck.txt", "mimeType": "text/plain", "buffer": sample.encode()})
    page.wait_for_function("document.querySelector('#items').length === 3")
    assert page.is_checked("#cleanSlabs")
    cleaned = export()
    tiles = [line.split("|") for line in cleaned.splitlines() if line.startswith("piece|")]
    assert len(tiles) == 4
    assert all(float(tile[5]) == 0.1 and tile[8] == "1" for tile in tiles)
    assert page.locator("#items option").count() == 3
    page.uncheck("#cleanSlabs")
    assert export().count("piece|") == 3
    page.check("#cleanSlabs")
    assert export() == cleaned
    # Raised copies preserve custom names, including at the UTF-8 byte limit.
    page.fill("#gameTitle", "Villa Simm")
    assert "name = Villa Simm +10cm\n" in export("#raised")
    assert "name = Villa Simm\n" in export()
    page.fill("#gameTitle", "é" * 20)
    page.select_option("#rise", "30")
    assert "name = " + "é" * 17 + " +30cm\n" in export("#raised")
    assert page.input_value("#gameTitle") == "é" * 20
    page.fill("#gameTitle", "")
    page.select_option("#rise", "10")
    assert "name = Deck +10cm\n" in export("#raised")

    # Two identical slabs plus 3,499 preserved records fit only after cleanup.
    records = "".join(f"moved|{i:x}|0|0|0\n" for i in range(1, 3500))
    limit_sample = "name = Limit\nplan = lot24\nclear = 0\n# piece|model|name\n" + slab(1)*2 + records
    page.set_input_files("#file", {"name": "Limit.txt", "mimeType": "text/plain", "buffer": limit_sample.encode()})
    page.wait_for_function("document.querySelector('#items').length === 2")
    page.evaluate("""() => {
        window.warnings = []
        window.originalConfirm = window.confirm
        window.confirm = text => { window.warnings.push(text); return true }
    }""")
    assert export().count("moved|") == 3499
    assert page.evaluate("warnings.length") == 0
    page.uncheck("#cleanSlabs")
    assert export().count("moved|") == 3499
    assert "3,501" in page.evaluate("warnings[0]") and "3,500" in page.evaluate("warnings[0]")
    page.evaluate("""() => {
        window.saved = null
        window.confirm = text => { window.warnings.push(text); return false }
    }""")
    page.click("#raised")
    assert page.evaluate("warnings.length === 2 && saved === null")
    page.evaluate("window.confirm = window.originalConfirm")
    page.check("#cleanSlabs")
    # A 3.15 m panel on a raised deck needs a 3.25 m rise, even with a lower edge tile.
    tall = (
        "name = Tall walls\nplan = lot24\nclear = 0\n"
        "piece|prop_am_code_block_5x5|Floor|0|0|0.100|0|0|1\n"
        "piece|prop_am_code_block_1x1|Edge|3|0|0.095|0|0|1\n"
        "piece|mint_bk04_penthouse_sliding_door_04|Glass|0|0|0.200|0|0|1.071465\n"
    )
    page.set_input_files("#file", {"name": "Tall.txt", "mimeType": "text/plain", "buffer": tall.encode()})
    page.wait_for_function("document.querySelector('#items').length === 3")
    page.click("#clone")
    exact = export()
    assert "|3.350|" in exact and "|3.345|" in exact and "|3.450|" in exact
    page.click("#undo")
    page.select_option("#copyMode", "all")
    page.click("#clone")
    fitted = export()
    assert fitted.count("|3.350|") == 2 and "|3.450|" in fitted
    page.click("#undo")
    page.uncheck("#fitWalls")
    page.click("#clone")
    low = export()
    assert "|3.200|" in low
    page.click("#alignUpper")
    assert export() == fitted
    page.click("#undo")
    assert export() == low
    # A partial destination and recessed supports must not suppress source pieces.
    layout = tall + (
        "piece|mint_rt_pillar_low_01a|Post|1|0|-0.330|0|0|1.02\n"
        "piece|prefab_sqr_concretewall_half|Wall|2|1|-0.306|1.5708|0|1\n"
        "piece|prop_am_code_block_5x5|Platform|1|1|3.334|0|0|1.36\n"
    )
    page.set_input_files("#file", {"name": "Partial.txt", "mimeType": "text/plain", "buffer": layout.encode()})
    page.wait_for_function("document.querySelector('#items').length === 6")
    page.select_option("#copyMode", "exact")
    page.check("#fitWalls")
    original = export()
    page.click("#clone")
    result = export()
    assert result.count("piece|") == 10 and "|2.920|" in result and "|2.944|" in result
    page.click("#clone")
    assert export() == result
    page.click("#undo")
    page.click("#undo")
    assert export() == original
    # Shift-click twice to toggle one piece, then drag the remaining pair.
    import math
    def positions():
        return [[float(v) for v in line.split("|")[3:]] for line in export().splitlines() if line.startswith("piece|")]
    layout="name = Multi\nplan = lot24\nclear = 0\n"+''.join(f"piece|prop_am_code_block_1x1|Slab|{x}|0|0|0|0|1\n" for x in [-2,0,2])
    page.set_input_files('#file',{'name':'test.txt','mimeType':'text/plain','buffer':layout.encode()})
    page.wait_for_function("document.querySelector('#items').length===3")
    page.click('#plan')
    bb=page.locator('#c').bounding_box()
    x=bb['x']+bb['width']/2;y=bb['y']+bb['height']/2
    unit=bb['height']/(2*math.tan(math.radians(21))*(12*3.55-.1)*max(1,bb['height']/bb['width']))
    page.mouse.click(x-2*unit,y)
    page.keyboard.down('Shift');page.mouse.click(x,y);page.mouse.click(x+2*unit,y);page.mouse.click(x+2*unit,y);page.keyboard.up('Shift')
    assert '2 items' in page.inner_text('#title')
    before=positions()
    def move():
     page.mouse.move(x-2*unit,y);page.mouse.down();page.mouse.move(x-2*unit,y+3*unit,steps=4);page.mouse.up()
    move()
    after=positions()
    assert after[0][1]==after[1][1]!=0 and after[2]==before[2] and '2 items' in page.inner_text('#title')
    def scroll_height(dy):
        return page.locator('#c').evaluate("""(el,dy)=>!el.dispatchEvent(new WheelEvent(
            'wheel',{deltaY:dy,ctrlKey:true,cancelable:true,bubbles:true}))""",dy)
    assert scroll_height(-100)
    up=positions()
    assert up[0][2]==up[1][2]>0 and up[2]==after[2]
    assert scroll_height(100) and positions()==after
    page.keyboard.press('PageUp')
    raised=positions()
    assert raised[0][2]==raised[1][2]>0 and raised[2]==before[2]
    page.keyboard.press('Control+z');assert positions()==after
    page.keyboard.press('Control+z');assert positions()==up
    page.keyboard.press('Control+z');assert positions()==after
    page.keyboard.press('Control+z');assert positions()==before
    page.click('#plan')
    page.keyboard.down('w');page.wait_for_timeout(400);page.keyboard.up('w')
    page.fill('#q','prop_am_code_block_1x1')
    page.locator('#cards button').first.click()
    assert positions()[-1][1]>0
    # Dispatch each tap within one frame and measure the camera target via placement.
    page.click("#new")
    page.click("#plan")
    page.select_option("#snap", "0")
    page.uncheck("#magnet")
    page.fill("#q", "prop_am_code_block_1x1")
    page.evaluate("""() => {
        const send = (type, key, shiftKey) =>
            window.dispatchEvent(new KeyboardEvent(type, {key, shiftKey}))
        for (const fast of [false, true, false]) {
            if (fast) send('keydown', 'Shift', true)
            send('keydown', 'w', fast)
            send('keyup', 'w', fast)
            if (fast) send('keyup', 'Shift', false)
            document.querySelector('#cards button').click()
        }
    }""")
    a, b, c = [row[1] for row in positions()]
    assert a > 0 and abs((b-a) - 3*a) < .003 and abs((c-b) - a) < .003
    page.click('#new')
    page.fill('#q','prop_am_orn_cat_01a')
    page.locator('#cards button').first.click()
    assert not page.is_checked('#sizeBlock')
    assert 'Photo shape' in page.inner_text('#asset')
    cat=export()
    page.check('#sizeBlock')
    assert 'Size block' in page.inner_text('#asset') and export()==cat
    page.reload()
    page.wait_for_function("document.querySelector('#items').length === 216")
    page.click('#new')
    page.fill('#q','prop_am_orn_cat_01a')
    page.locator('#cards button').first.click()
    assert page.is_checked('#sizeBlock')
    blocked=export()
    page.uncheck('#sizeBlock')
    assert 'Photo shape' in page.inner_text('#asset') and export()==blocked
    assert not errors, errors
    assert not requests, requests


if __name__ == "__main__":
    with sync_playwright() as api:
        browser = api.chromium.launch(executable_path=os.getenv("CHROMIUM"), args=["--enable-unsafe-swiftshader"])
        try:
            check(browser)
            print("VIsion smoke test passed")
        finally:
            browser.close()
