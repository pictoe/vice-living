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
    page.goto((ROOT / "build/index.html").as_uri())
    page.wait_for_function("document.querySelector('#items').length === 216")
    assert page.input_value("#lot") == "lot24"
    assert page.locator("#new").evaluate("el => getComputedStyle(el).backgroundColor") == "rgb(255, 218, 85)"

    # Exercise the file picker path without granting filesystem access.
    page.evaluate("""() => {
        window.showSaveFilePicker = async options => ({
            name: options.suggestedName,
            createWritable: async () => ({
                write: async text => {window.saved = text},
                close: async () => {}
            })
        })
    }""")

    def export():
        page.evaluate("window.saved = null")
        page.click("#save")
        page.wait_for_function("!!window.saved")
        return page.evaluate("window.saved")

    assert export() == (ROOT / "Villa-Corsa.txt").read_text(encoding="utf8")
    page.click("#new")
    assert page.locator("#items option").count() == 0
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
    assert not errors, errors
    assert not requests, requests


if __name__ == "__main__":
    with sync_playwright() as api:
        browser = api.chromium.launch(executable_path=os.getenv("CHROMIUM"), args=["--enable-unsafe-swiftshader"])
        try:
            check(browser)
            print("Corsa Studio smoke test passed")
        finally:
            browser.close()
