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
import re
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
  progress, #status { display: none; }   /* (the page's code sets them; the meadow shows them, above Install) */
  #meadow { position: relative; height: 64px; margin: 8px 0 6px; border-radius: 6px;
            background: linear-gradient(#6eb24c, #4e923c); overflow: hidden; }
  #meadow .path { position: absolute; left: 0; right: 0; bottom: 8px; height: 4px; background: #3f7a30; }
  #meadow .done { position: absolute; left: 0; bottom: 8px; height: 4px; width: 0; background: #ffd660; }
  #meadow img { position: absolute; bottom: 6px; left: 0; width: 80px; height: 52px; image-rendering: pixelated;
                transition: left .4s linear; }
  #meadow .pct { position: absolute; right: 10px; top: 6px; font-size: 13px; color: #fff; font-weight: 600; }
  #cowsay { min-height: 1.6em; font-weight: 600; margin: 0 0 16px; }
  #cowsay.wait { color: #d0342c; }
  #cowsay.fertig { font-size: 20px; color: #3f9a30; }
  .fine { margin: 8px 0 0; }
"""
POLKA_HTML = """<div id="alps"><img src="@PIC@" alt="An alpine meadow at sunset: a chalet, a cow and a couple in Lederhosen and Dirndl"></div>
  <p class="small">While Polka-FM is being installed the FM-1's screen goes dark. That is normal: it lights up again
    when the FM-1 restarts by itself.</p>"""
POLKA_METER = """<div id="meadow"><div class="path"></div><div class="done" id="done"></div>
    <img id="cow" src="@COW@" alt="The cow walks across as it installs"><span class="pct" id="pct"></span></div>
  <p id="cowsay"></p>"""
POLKA_JS = """
setInterval(() => {   /* the cow walks with the progress bar; under it, what is happening */
  const v = Math.max(0, Math.min(100, Number($("bar").value) || 0)), m = $("meadow");
  $("cow").style.left = `${(m.clientWidth - 84) * v / 100}px`;
  $("done").style.width = `${v}%`;
  $("pct").textContent = v > 0 ? `${Math.floor(v)} %` : "";
  $("cowsay").textContent = $("status").textContent;
  $("cowsay").classList.toggle("fertig", lastKey === "done");
  $("cowsay").classList.toggle("wait", writing && lastKey !== "done");
}, 100);
"""
# the progress (v0.31; v0.5 a smoother cow; 1.0 no stall): the check (to 8 %), then the FM-1 reading the image takes the
# cow only to 45 % (it is quick); after that the FM-1 writes its flash and restarts without a word (~35 s), so as soon as
# its requests have been quiet for 0.8 s the cow walks on at a steady pace by the clock, easing off as it nears 97 %
# instead of stalling (it never asks for the image's last bytes, so "the last block" cannot start the walk); when the
# FM-1 has restarted and reported its identity again (fm1ota.js install / resume) it trots the rest of the way to 100 %
# in about 1.5 s, then "Fertig". The log lines carry the time since Install ("+21.4 s write 880"), to tune WALK_S.
POLKA_STEP = """let pct = 0;
    const show = (v) => { pct = Math.max(pct, Math.min(100, v)); $("bar").value = pct; };
    let walk = null, trot = null, quiet = null, wrote = false, tStart = Date.now(), tLast = Date.now();
    const WALK_S = 35;                                  /* the usual flash write + restart */
    const QUIET_MS = 800;                               /* no request for this long while writing: the flash write */
    const walkOn = () => {                              /* the steady walk after the reading: on to 97 %, easing off */
      if (walk || trot) return;
      const t0 = Date.now(), p0 = pct;              /* from where the cow stands: no jump */
      walk = setInterval(() => {
        if (!writing) { clearInterval(walk); walk = null; return; }
        const x = (Date.now() - t0) / 1000 / WALK_S;    /* 1 at the usual time; on past it, slower and slower */
        show(p0 + (97 - p0) * (x < 0.8 ? x : 0.8 + 0.2 * (1 - Math.exp(-(x - 0.8) * 2))));
      }, 100);
    };
    const step = (k, a, addr) => {
      if (k === "start") tStart = Date.now();
      tLast = Date.now();
      log(`+${((tLast - tStart) / 1000).toFixed(1)} s ${k} ${a ?? ""}`);
      if (!quiet && k !== "done") quiet = setInterval(() => {   /* the FM-1 has gone quiet: it is writing its flash */
        if (!writing) { clearInterval(quiet); quiet = null; return; }
        if (wrote && Date.now() - tLast >= QUIET_MS) walkOn();
      }, 100);
      if (k === "start") { sayK("start"); show(1); }
      if (k === "verify") { sayK("verify"); show(1 + 7 * Math.min(1, a / 74)); }
      if (k === "loader") { sayK("loader"); show(8); }
      if (k === "write") {
        sayK("write"); wrote = true;
        const f = Math.min(1, addr !== undefined ? (addr + 512) / image.length : (a * 512) / image.length);
        if (!walk) show(8 + 37 * f);
        if (f >= 1) walkOn();
      }
      if (k === "reboot") { sayK("reboot"); walkOn(); }
      if (k === "done") {
        if (walk) { clearInterval(walk); walk = null; }
        if (quiet) { clearInterval(quiet); quiet = null; }
        if (trot) return;
        const t0 = Date.now(), p0 = pct;
        trot = setInterval(() => {                      /* the last bit at a trot, ~1.5 s */
          const x = Math.min(1, (Date.now() - t0) / 1500);
          show(p0 + (100 - p0) * x);
          if (x >= 1) { clearInterval(trot); trot = null; sayK("done"); }
        }, 50);
      }
    };"""

REBRAND = [
    ("<title>Felucca</title>", "<title>Polka-FM installer</title>"),
    ("<h1>Felucca</h1>", "<h1>@NAME@</h1>\n  @ALPS@"),
    # (v0.4) no "connect directly" line; the test-build note, the disclaimer and the Transporter tip under Install
    ('''  <p class="small" data-t="direct"></p>
  <p class="small" data-t="beta"></p>
  <p class="small"><span data-t="brick"></span>
    <a href="https://github.com/kurogedelic/FM-1-transporter" target="_blank" rel="noopener" style="color:inherit">FM-1-transporter</a></p>
''', ""),
    ('<p><button id="go" disabled data-t="install"></button></p>', '''@METER@
  <p><button id="go" disabled data-t="install"></button></p>
  <p class="small fine" data-t="beta"></p>
  <p class="small fine"><span data-t="brick"></span>
    <a href="https://github.com/kurogedelic/FM-1-transporter" target="_blank" rel="noopener" style="color:inherit">FM-1-transporter</a></p>'''),
    ("</style>", "@CSS@</style>"),
    ("let image = null;", "let image = null;\n@JS@"),
    ('done: "Done",', 'done: "Fertig! The FM-1 has restarted with Polka-FM: safe to unplug. Hol-la-di-ri-di-o! Press PLAY to start the band.",'),
    ('start: "Starting", verify: "Verifying", loader: "Switching to update mode", write: "Writing",',
     'start: "Starting. Don\'t unplug!", verify: "Checking the FM-1. Don\'t unplug!", loader: "Switching to update mode. Don\'t unplug!", write: "Installing Polka-FM. Don\'t unplug!",'),
    ('reboot: "Restarting",', 'reboot: "Almost there: the FM-1 is restarting. Don\'t unplug yet!",'),
    ('error: "Error: ",', 'error: "Something went wrong. Unplug the USB cable, plug it in again and press Install again. The details: ",'),
    ('denied: "MIDI (SysEx) access was not allowed. Allow MIDI in the site settings (address bar) and press Install again.",',
     'denied: "The browser was not allowed to talk to the FM-1. Click the icon at the left of the address bar, allow MIDI, then press Install again.",'),
    ('notfound: "FM-1 not found. Check the USB cable (a data cable), close other apps that use MIDI, and press Install again.",',
     'notfound: "No FM-1 found. Is it switched on? Use a USB cable that carries data (not a charging-only one), plug it straight into the computer, close other music apps, and press Install again.",'),
    ('noreturn: "The FM-1 did not come back. Power-cycle it.",',
     'noreturn: "The FM-1 has not reported back after restarting, so it is not confirmed yet. Leave the cable in. If its screen shows the Alps, it worked and you can unplug. If the screen stays dark after a minute, switch it off and on, then press Install again.",'),
    ('badpkg: "The file to install is damaged. Reload the page.",',
     'badpkg: "The firmware inside this page is damaged. Download it again.",'),
    ("say(`Felucca ${meta.version}`);", "say(meta.version);"),
    ("""const total = 74 + 1167;
    const step = (k, a) => {
      log(`${k} ${a ?? ""}`);
      if (k === "start") sayK("start");
      if (k === "verify") { sayK("verify"); $("bar").value = (a / total) * 100; }
      if (k === "loader") sayK("loader");
      if (k === "write") { sayK("write"); $("bar").value = ((74 + a) / total) * 100; }
      if (k === "reboot") sayK("reboot");
      if (k === "done") { $("bar").value = 100; sayK("done"); }
    };""", "@STEP@"),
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
    ver = re.search(r"\bv(\d[\w.]*)", label)          # the header: "Polka-FM (v0.4)"
    html = html.replace("@NAME@", f"Polka-FM (v{ver.group(1)})" if ver else "Polka-FM")
    html = (html.replace("@ALPS@", POLKA_HTML.replace("@PIC@", pic)).replace("@METER@", POLKA_METER.replace("@COW@", cow))
            .replace("@CSS@", POLKA_CSS).replace("@JS@", POLKA_JS).replace("@STEP@", POLKA_STEP))
    Path(out).write_text(html, encoding="utf-8")
    print(f"installer: {out} ({len(html)} B), {label}, {product}")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:4])
