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


ART = Path(__file__).resolve().parent.parent / "assets" / "installer"   # (tools/gen_installer_art.py: the FM-1's screen)
SHOWCASE = "polka-fm-showcase.mp3"   # next to the page (the site, the build's files); its player stays hidden without it
SCENES = [("plattler", "Schuhplattler"), ("spin", "The arm-hook spin"), ("polka", "Polka couples"),
          ("stammtisch", "The Stammtisch"), ("under-table", "On the table"), ("cow-conga", "The cow conga"),
          ("tuba-hat", "The tuba's flying hat"), ("yodeler", "The yodeler"), ("waitress", "Ten mugs")]


def art_uri(name):
    return "data:image/png;base64," + base64.b64encode((ART / f"{name}.png").read_bytes()).decode()


# the page's look (1.0, the party page): the beer tent's colours, the Bavarian diamonds and the pennants along the top,
# the firmware's own pictures; the fun first, then the install in three steps, the first song, and the small print at
# the end. The Alps, the meadow and the cow as before (the original <progress> stays, hidden: the page's code sets it)
POLKA_CSS = """
  :root, :root[data-theme="dark"] { --bg: #fff4dc; --fg: #3a2414; --dim: #7a5a40; }
  @media (prefers-color-scheme: dark) {
    :root:not([data-theme="light"]) { --bg: #fff4dc; --fg: #3a2414; --dim: #7a5a40; } }
  body::before { content: ""; display: block; height: 34px; background:   /* the Bavarian diamonds, the pennants */
    url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='24' height='18'%3E%3Cpath d='M12 0 24 9 12 18 0 9z' fill='%232f7fd8'/%3E%3C/svg%3E") 0 0 / 24px 18px repeat-x,
    url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='60' height='16'%3E%3Cpath d='M0 0h20L10 14z' fill='%23d0342c'/%3E%3Cpath d='M20 0h20L30 14z' fill='%233f9a30'/%3E%3Cpath d='M40 0h20L50 14z' fill='%23f5b82e'/%3E%3C/svg%3E") 0 18px / 60px 16px repeat-x,
    linear-gradient(#fff, #fff) 0 0 / 100% 18px no-repeat; }
  main { max-width: 760px; padding-top: 0; }
  .lang { margin-top: 12px; }
  h1 .ver { font-size: 22px; color: #6b4226; text-shadow: none; vertical-align: super; }
  h1 { font: 700 46px/1.1 Georgia, "Times New Roman", serif; color: #d0342c; margin: 28px 0 6px; text-align: center;
       text-shadow: 2px 2px 0 #f5b82e; }
  .tag { text-align: center; font-size: 20px; font-weight: 600; margin: 0 0 22px; }
  h2 { font: 700 30px/1.2 Georgia, "Times New Roman", serif; color: #6b4226; margin: 48px 0 12px; }
  h2 .em { color: #d0342c; }
  h3 { font-size: 18px; margin: 10px 0 4px; color: #6b4226; }
  .lead { font-size: 18px; }
  .jump { text-align: center; margin: 22px 0 0; }
  .jump a { display: inline-block; background: #3f9a30; color: #fff; font-weight: 700; text-decoration: none;
            padding: 10px 24px; border-radius: 999px; box-shadow: 0 4px 0 #2b6b21; }
  img.px { image-rendering: pixelated; display: block; }
  #alps { margin: 0 auto 8px; max-width: 480px; }
  #alps img { width: 100%; border-radius: 10px; box-shadow: 0 6px 0 #6b4226; }
  .cards { display: grid; grid-template-columns: repeat(auto-fill, minmax(220px, 1fr)); gap: 18px; margin: 24px 0; }
  .card { background: #fff; border: 3px solid #6b4226; border-radius: 12px; padding: 12px; box-shadow: 4px 4px 0 #f5b82e; }
  .card img { width: 100%; border-radius: 6px; }
  .card p { margin: 0; font-size: 15px; }
  .k { font: 700 12px/1 -apple-system, BlinkMacSystemFont, "Helvetica Neue", Arial, sans-serif; white-space: nowrap;
       background: #3a2414; color: #fff4dc; border-radius: 4px; padding: 3px 6px; vertical-align: 1px; }
  .strip { display: flex; gap: 10px; overflow-x: auto; padding: 4px 0 12px; }
  .strip figure { margin: 0; flex: 0 0 150px; text-align: center; font-size: 13px; color: var(--dim); }
  .strip img { width: 150px; height: 150px; border-radius: 8px; border: 3px solid #6b4226; box-sizing: border-box; }
  #hear { background: #6b4226; color: #fff4dc; border-radius: 12px; padding: 16px 18px; margin: 28px 0; }
  #hear h3 { color: #f5b82e; margin-top: 0; }
  #hear audio { width: 100%; margin-top: 8px; }
  #hear p { margin: 0; }
  #tent { background: #fff; border: 3px solid #3f9a30; border-radius: 14px; padding: 18px 20px 4px; }
  .steps { counter-reset: s; list-style: none; padding: 0; margin: 0 0 12px; }
  .steps li { counter-increment: s; position: relative; padding: 5px 0 12px 54px; min-height: 40px; }
  .steps li::before { content: counter(s); position: absolute; left: 0; top: 0; width: 40px; height: 40px;
       border-radius: 50%; background: #d0342c; color: #fff; font: 700 22px/40px Georgia, serif; text-align: center; }
  #go { background: #d0342c; color: #fff; font-size: 22px; font-weight: 700; padding: 12px 44px; border-radius: 999px;
        box-shadow: 0 4px 0 #8c1f19; }
  #go:not(:disabled):hover { background: #e2453c; }
  table.ctl { border-collapse: collapse; width: 100%; font-size: 15px; margin-bottom: 16px; }
  table.ctl td { padding: 7px 8px; border-top: 1px dashed #d8bf99; vertical-align: top; }
  table.ctl td:first-child { white-space: nowrap; width: 1%; }
  footer.prost { text-align: center; margin: 44px 0 0; font-size: 18px; }
  footer.prost img { margin: 0 auto 6px; width: 240px; border-radius: 8px; }
  #fine { margin-top: 56px; padding-top: 4px; border-top: 3px double #d8bf99; }
  #fine h2 { font-size: 20px; color: var(--dim); margin-top: 16px; }
  details summary { cursor: pointer; color: var(--dim); font-size: 13px; }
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
"""
# the top: the pennants, the name (the <h1> before this), the Alps, the party, the three steps up to the meadow
POLKA_HTML = """<p class="tag">Your FM-1 is about to become a four-piece polka band. Prost!</p>
  <div id="alps"><img class="px" src="@PIC@" alt="An alpine meadow at sunset: a chalet, a cow and a couple in Lederhosen and Dirndl"></div>

  <h2>Willkommen im <span class="em">Festzelt!</span></h2>
  <p class="lead">Polka-FM turns the little M-VAVE FM-1 into a whole oompah band that fits in your coat pocket.
    Switch it on, press <span class="k">PLAY</span>, and the <b>tuba</b>, the <b>baritone horn</b>, the
    <b>accordion</b> (or the <b>trombone</b>) and the <b>clarinet</b> strike up. No menus, no manual, no music
    degree: every knob does one happy thing.</p>
  <p class="lead">You are the bandleader. Wave the clarinet in, swing the band up into the trio, let the beer tent
    clap along and shout "Hey!", and sing on the keys yourself: hold a note and she yodels. At every break two mugs
    clink on the screen and the whole tent shouts <b>"Prost!"</b> Polka, waltz or a rolling 6/8, and a fresh tune
    every time. Gemütlichkeit guaranteed.</p>
  <p class="jump"><a href="#install">Join the party: install it now &darr;</a></p>

  <div id="hear" hidden>
    <h3>&#127930; Hear the band</h3>
    <p>Polka-FM, straight out of an FM-1:</p>
    <audio id="showcase" controls preload="metadata" src="@MP3@"></audio>
  </div>

  <div class="cards">
    <div class="card"><img class="px" src="@BAND@" alt="The playing screen: tuba, baritone, accordion and clarinet">
      <h3>A whole band, four knobs</h3>
      <p><span class="k">KNOB 1</span> to <span class="k">KNOB 4</span> are your musicians: off, or 1 to 5 for how
        busy they play. Real polka tunes, with endings that land right where your feet expect them.</p></div>
    <div class="card"><img class="px" src="@PROST@" alt="Two beer mugs clink: PROST!">
      <h3>Prost!</h3>
      <p><span class="k">OCT+</span> breaks into the trio, <span class="k">OCT&minus;</span> brings everyone home.
        The mugs clink, the tent cheers, the key goes up and so does the mood.</p></div>
    <div class="card"><img class="px" src="@YODEL@" alt="A yodeler on his mountain peak">
      <h3>Sing and yodel</h3>
      <p>The keys are your singer. Tap for "aah", hold for vibrato, hold a little longer and she yodels.
        Hold <span class="k">FX</span> and every note yodels at once. Hol-la-di-ri-di-o!</p></div>
    <div class="card"><img class="px" src="@TABLE@" alt="A girl dances on the table while the lads sleep under it">
      <h3>Dancing on the table</h3>
      <p>Press <span class="k">HOME</span> while the band plays and the screen becomes a dance floor: nine pixel
        scenes in time with the music. The band plays on.</p></div>
    <div class="card"><img class="px" src="@STAMM@" alt="Two friends at the Stammtisch clink their mugs">
      <h3>The whole tent joins in</h3>
      <p><span class="k">LFO</span> and they clap on the backbeat; hold it and they shout <b>"Hey!"</b>
        Turn <span class="k">PRESETS</span> up for a bigger hall, all the way "over the top of the mountain".</p></div>
    <div class="card"><img class="px" src="@BOTTLES@" alt="Five beer bottles in the meadow, one of them full">
      <h3>Keep the good ones</h3>
      <p>Played one you loved? <span class="k">REC</span> keeps it in one of five beer bottles, every knob turn
        and every yodel. <span class="k">PLAY</span> pours it again, note for note.</p></div>
  </div>

  <h3>The dance floor: nine scenes behind <span class="k">HOME</span></h3>
  <div class="strip">@STRIP@</div>

  <h2 id="install">Join the party in <span class="em">three steps</span></h2>
  <div id="tent">
  <ol class="steps">
    <li><b>Plug your FM-1 into the computer</b> with a USB cable that carries data (not a charge-only one), straight
      into the computer, and switch it on.</li>
    <li><b>Open this page in Chrome or Edge.</b> They can talk to the FM-1 over USB; Safari and Firefox can't.</li>
    <li><b>Press Install</b> and say yes when the browser asks to use your MIDI devices. The cow walks across the
      meadow while it installs, about a minute. Don't unplug until it says <b>Fertig!</b></li>
  </ol>
  <p class="small">The FM-1's screen goes dark while Polka-FM is being installed. That is normal: it lights up again
    when the FM-1 restarts by itself. The same page works for every FM-1, old and new.</p>"""
# after Install: the box closes, the first song, the cheers, then the small print (the disclaimer, the way back to the
# official firmware, the log and the credits follow it, as the original page has them)
POLKA_END = """
  </div>

  <h2>Your <span class="em">first song</span></h2>
  <p>Switch on and the Alps appear. Then:</p>
  <table class="ctl">
    <tr><td><span class="k">OCT&minus;</span> <span class="k">OCT+</span></td><td>Before you start, pick the meter:
      <b>4/4</b> the polka, <b>3/4</b> the waltz, or <b>6/8</b>. The picture shows which one. Can you find where?</td></tr>
    <tr><td><span class="k">PLAY</span></td><td>A four-bar intro and the band is off. Press it again for an outro with
      a big last chord; hold it to stop at once.</td></tr>
    <tr><td><span class="k">KNOB 1</span> to <span class="k">KNOB 4</span></td><td>Tuba, baritone, accordion (turn
      further for the trombone), clarinet: off, then 1 to 5.</td></tr>
    <tr><td><span class="k">SELECT</span></td><td>The tempo, 80 to 140 BPM.</td></tr>
    <tr><td><span class="k">MASTER</span> <span class="k">GLO</span></td><td>The volume. <span class="k">GLO</span>
      picks one musician for <span class="k">MASTER</span> to set.</td></tr>
    <tr><td><span class="k">ALGORITHM</span></td><td>The chord: I, IV or V7, low or high. The band follows.</td></tr>
    <tr><td><span class="k">OCT+</span> <span class="k">OCT&minus;</span></td><td>A break up into the trio, or back
      home. Prost!</td></tr>
    <tr><td><span class="k">SEL</span></td><td>A quiet key change to the chord that is sounding.</td></tr>
    <tr><td>The keys</td><td>Sing. Hold a note to yodel; hold <span class="k">FX</span> and everything yodels.</td></tr>
    <tr><td><span class="k">LFO</span></td><td>The tent claps along. Held: "Hey!"</td></tr>
    <tr><td><span class="k">PRESETS</span></td><td>The reverb, from a dry room to the top of the mountain.</td></tr>
    <tr><td><span class="k">EDIT</span></td><td>The harmony mode, five beer glasses: from the full mug with foam (the
      home key) to the glass upside down (minor).</td></tr>
    <tr><td><span class="k">HOME</span></td><td>Pleasure mode: the dance floor. Again for business mode.</td></tr>
    <tr><td><span class="k">ARP</span></td><td>Speaker mode, for the FM-1's own little speaker. Off for headphones.</td></tr>
    <tr><td><span class="k">REC</span></td><td>On the start screen: keep the song you just played in a beer bottle.</td></tr>
  </table>
  <p>Got a MIDI keyboard? Plug it into TRS MIDI IN: channel 1 is the singer, 2 to 5 take over a musician.
    Everything else is in the <a href="https://github.com/thsim42/Polka-FM/blob/main/POLKA.md" target="_blank"
    rel="noopener" style="color:inherit">full guide to the controls</a>.</p>

  <footer class="prost"><img class="px" src="@PROST@" alt="PROST!">
    <b>Viel Spaß, and see you on the dance floor!</b></footer>

  <div id="fine">
  <h2>The small print</h2>
  <p class="small" data-t="beta"></p>
  <p class="small"><span data-t="brick"></span>
    <a href="https://github.com/kurogedelic/FM-1-transporter" target="_blank" rel="noopener" style="color:inherit">FM-1-transporter</a></p>
  <p class="small">The technical bits: @NAME@ is custom firmware for the M-VAVE FM-1, a fork of Felucca. This page
    carries the whole firmware inside it and installs it over USB with Web MIDI (SysEx); nothing is uploaded anywhere.
    One file for every FM-1, with the old (Puya) or the new (UC25HQ80) flash chip. Source, builds and issues:
    <a href="https://github.com/thsim42/Polka-FM" target="_blank" rel="noopener" style="color:inherit">github.com/thsim42/Polka-FM</a>.</p>"""
# the player shows itself once the recording is there (on the site and next to the downloaded page; not without it)
POLKA_HEAR_JS = """
$("showcase").addEventListener("loadedmetadata", () => { $("hear").hidden = false; });
"""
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
    ("<h1>Felucca</h1>", "<h1>@H1@</h1>\n  @ALPS@"),
    ('  <p data-t="intro"></p>\n  <p data-t="warn"></p>\n', ""),   # (1.0: the three steps say it)
    # (v0.4) no "connect directly" line; the test-build note, the disclaimer and the Transporter tip under Install
    ('''  <p class="small" data-t="direct"></p>
  <p class="small" data-t="beta"></p>
  <p class="small"><span data-t="brick"></span>
    <a href="https://github.com/kurogedelic/FM-1-transporter" target="_blank" rel="noopener" style="color:inherit">FM-1-transporter</a></p>
''', ""),
    ('<p><button id="go" disabled data-t="install"></button></p>', '''@METER@
  <p><button id="go" disabled data-t="install"></button></p>@END@'''),
    ("</main>", "</div>\n</main>"),                 # (the small print's box)
    ("</style>", "@CSS@</style>"),
    ("let image = null;", "let image = null;\n@JS@"),
    ("let writing = false, stock = null,", "@HEAR@let writing = false, stock = null,"),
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
     'beta: "Polka-FM is a fork of Felucca; report problems at github.com/thsim42/Polka-FM.'),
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
            .replace("@END@", POLKA_END).replace("@HEAR@", POLKA_HEAR_JS)
            .replace("@CSS@", POLKA_CSS).replace("@JS@", POLKA_JS).replace("@STEP@", POLKA_STEP))
    strip = "".join(f'<figure><img class="px" src="{art_uri(n)}" alt="{t}"><figcaption>{t}</figcaption></figure>'
                    for n, t in SCENES)
    for mark, val in (("@MP3@", SHOWCASE), ("@STRIP@", strip), ("@BAND@", art_uri("band")), ("@PROST@", art_uri("prost")),
                      ("@YODEL@", art_uri("yodeler")), ("@TABLE@", art_uri("under-table")),
                      ("@STAMM@", art_uri("stammtisch")), ("@BOTTLES@", art_uri("bottles"))):
        html = html.replace(mark, val)
    ver = re.search(r"\bv(\d[\w.]*)", label)          # the header: "Polka-FM (v0.4)"
    html = html.replace("@NAME@", f"Polka-FM (v{ver.group(1)})" if ver else "Polka-FM")
    html = html.replace("@H1@", f'Polka-FM <span class="ver">{ver.group(1)}</span>' if ver else "Polka-FM")
    Path(out).write_text(html, encoding="utf-8")
    print(f"installer: {out} ({len(html)} B), {label}, {product}")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:4])
