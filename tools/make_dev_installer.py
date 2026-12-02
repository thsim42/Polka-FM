#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Make a one-file installer page for a test build: the web installer (web/index_pkg.html) with the
package inside it, so it opens straight from the downloaded folder (no server, no hosting).

  tools/make_dev_installer.py build/felucca.fwsc LABEL OUT.html

LABEL is shown as the version on the page (e.g. the commit). Open OUT.html in Chrome or Edge.
"""
import base64
import io
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "web"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_site  # noqa: E402  (same page, same checks as the published installer)
import gen_polka_art  # noqa: E402  (the start screen's picture, the cow)


def png_uri(im):
    b = io.BytesIO()
    im.save(b, "PNG", optimize=True)
    return "data:image/png;base64," + base64.b64encode(b.getvalue()).decode()


def alps():
    """the Alps at the top (the FM-1's start screen, 4x), and the meadow the cow walks across as the progress bar"""
    from PIL import Image
    pic = gen_polka_art.preview(gen_polka_art.draw(), "", "11111", sel=-1)   # (the meter stays a surprise)
    pic = pic.resize((480, 480), Image.NEAREST)
    cow = gen_polka_art.cow_sprite().resize((80, 52), Image.NEAREST)
    return png_uri(pic), png_uri(cow)


# the page's look: the picture, the meadow, the cow (the original <progress> stays, hidden: the page's code sets it)
POLKA_CSS = """
  #alps { margin: 0 0 24px; }
  #alps img { display: block; width: 100%; max-width: 480px; image-rendering: pixelated; border-radius: 6px; }
  progress { display: none; }
  #meadow { position: relative; height: 64px; margin-top: 20px; border-radius: 6px;
            background: linear-gradient(#6eb24c, #4e923c); overflow: hidden; }
  #meadow .path { position: absolute; left: 0; right: 0; bottom: 8px; height: 4px; background: #3f7a30; }
  #meadow .done { position: absolute; left: 0; bottom: 8px; height: 4px; width: 0; background: #ffd660; }
  #meadow img { position: absolute; bottom: 6px; left: 0; width: 80px; height: 52px; image-rendering: pixelated;
                transition: left .4s linear; }
  #meadow .pct { position: absolute; right: 10px; top: 6px; font-size: 13px; color: #fff; font-weight: 600; }
  #status.fertig { font-size: 20px; font-weight: 600; }
"""
POLKA_HTML = """<div id="alps"><img src="@PIC@" alt="An alpine meadow at sunset: a chalet, a cow and a couple in Lederhosen and Dirndl"></div>
  <p class="small">While Polka-FM is being installed the FM-1's screen goes dark. That is normal: it lights up again
    when the FM-1 restarts by itself.</p>"""
POLKA_METER = """<div id="meadow"><div class="path"></div><div class="done" id="done"></div>
    <img id="cow" src="@COW@" alt="The cow walks across as it installs"><span class="pct" id="pct"></span></div>"""
POLKA_JS = """
setInterval(() => {   /* the cow walks with the progress bar */
  const v = Math.max(0, Math.min(100, Number($("bar").value) || 0)), m = $("meadow");
  $("cow").style.left = `${(m.clientWidth - 84) * v / 100}px`;
  $("done").style.width = `${v}%`;
  $("pct").textContent = v > 0 ? `${Math.round(v)} %` : "";
  $("status").classList.toggle("fertig", lastKey === "done");
}, 200);
"""

REBRAND = [
    ("<title>Felucca</title>", "<title>Polka-FM installer</title>"),
    ("<h1>Felucca</h1>", "<h1>Polka-FM</h1>\n  @ALPS@"),
    ('<progress id="bar" max="100" value="0"></progress>', '<progress id="bar" max="100" value="0"></progress>\n  @METER@'),
    ("</style>", "@CSS@</style>"),
    ("let image = null;", "let image = null;\n@JS@"),
    ('done: "Done",', 'done: "Fertig! Hol-la-di-ri-di-o! Polka-FM is on your FM-1. Press PLAY to start the band.",'),
    ('error: "Error: ",', 'error: "Something went wrong. Unplug the USB cable, plug it in again and press Install again. The details: ",'),
    ('denied: "MIDI (SysEx) access was not allowed. Allow MIDI in the site settings (address bar) and press Install again.",',
     'denied: "The browser was not allowed to talk to the FM-1. Click the icon at the left of the address bar, allow MIDI, then press Install again.",'),
    ('notfound: "FM-1 not found. Check the USB cable (a data cable), close other apps that use MIDI, and press Install again.",',
     'notfound: "No FM-1 found. Is it switched on? Use a USB cable that carries data (not a charging-only one), plug it straight into the computer, close other music apps, and press Install again.",'),
    ('noreturn: "The FM-1 did not come back. Power-cycle it.",',
     'noreturn: "The FM-1 did not restart by itself. Switch it off and on again.",'),
    ('badpkg: "The file to install is damaged. Reload the page.",',
     'badpkg: "The firmware inside this page is damaged. Download it again.",'),
    ("say(`Felucca ${meta.version}`);", "say(meta.version);"),
    ('beta: "Felucca 1.0 is a field-testing release; please report problems on GitHub.',
     'beta: "Polka-FM is a test build of a fork of Felucca; report problems at github.com/thsim42/Polka-FM.'),
]


def main(pkg, label, out):
    raw = Path(pkg).read_bytes()
    product = make_site.product_of(raw)
    if not product.startswith("FM-1_9"):
        raise SystemExit(f"{pkg}: identity {product!r} is not a Felucca-built package (FM-1_9xx)")
    if b"FELUCCA-LOADER-1" not in raw:
        raise SystemExit(f"{pkg}: no Felucca loader in it")
    web = make_site.HERE
    html = (web / "index_pkg.html").read_text(encoding="utf-8")
    lib = "\n".join(make_site.strip_module((web / f).read_text(encoding="utf-8"))
                    for f in ("fm1pkg.js", "fm1ota.js", "fm1backup.js"))
    data = "data:application/octet-stream;base64," + base64.b64encode(raw).decode()
    meta = json.dumps({"version": label, "product": product, "pkg": data})
    for mark in ("/*LIB*/", "/*META*/"):
        if html.count(mark) != 1:
            raise SystemExit(f"index_pkg.html must contain {mark} once; update make_dev_installer.py")
    html = html.replace("/*LIB*/", lib).replace("/*META*/", meta)
    for old, new in REBRAND:                        # Polka-FM's name on the page; Felucca's credits stay
        if html.count(old) != 1:
            raise SystemExit(f"index_pkg.html: {old!r} not found once; update REBRAND in make_dev_installer.py")
        html = html.replace(old, new)
    pic, cow = alps()
    html = (html.replace("@ALPS@", POLKA_HTML.replace("@PIC@", pic)).replace("@METER@", POLKA_METER.replace("@COW@", cow))
            .replace("@CSS@", POLKA_CSS).replace("@JS@", POLKA_JS))
    Path(out).write_text(html, encoding="utf-8")
    print(f"installer: {out} ({len(html)} B), {label}, {product}")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:4])
