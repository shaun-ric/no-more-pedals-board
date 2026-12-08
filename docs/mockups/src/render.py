"""Render the RigBench mockups (docs/mockups/src/*.html) to 1600x1000 PNGs in docs/mockups/.

Usage:  python3 docs/mockups/src/render.py
Needs Python Playwright and Google Chrome at /usr/bin/google-chrome. No network access is used: every
HTML file is self-contained (inline CSS, inline SVG icons, system fonts only).
"""
import pathlib
from playwright.sync_api import sync_playwright

SRC = pathlib.Path(__file__).resolve().parent
OUT = SRC.parent

SHOTS = [
    ("stage.html", "?s=playing", "stage-playing.png"),
    ("stage.html", "?s=loading", "stage-loading-and-warning.png"),
    ("stage.html", "?s=tuner", "stage-tuner.png"),
    ("stage.html", "?s=intune", "stage-tuner-in-tune.png"),
    ("setup.html", "", "setup.png"),
    ("setlist.html", "", "setlist.png"),
    ("edit.html", "", "edit.png"),
]


def main():
    with sync_playwright() as p:
        browser = p.chromium.launch(executable_path="/usr/bin/google-chrome", args=["--no-sandbox"])
        page = browser.new_page(viewport={"width": 1600, "height": 1000})
        for html, query, png in SHOTS:
            src = SRC / html
            if not src.exists():
                print("skip (missing):", html)
                continue
            page.goto(src.as_uri() + query)
            page.wait_for_load_state("load")
            page.screenshot(path=str(OUT / png))
            print("wrote", OUT / png)
        browser.close()


if __name__ == "__main__":
    main()
