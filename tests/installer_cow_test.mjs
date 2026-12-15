// The installer page's cow (tools/make_dev_installer.py POLKA_STEP) through a simulated install on a fake clock:
// a quick check, a quick read of the image (the FM-1 never asks for its last bytes), ~30 s of silence while the FM-1
// writes its flash, a quick restart. The cow must never stand still for more than ~1 s once it is moving, and never
// jump more than ~5 % at once, and it ends at 100 %. Run from the repo root: node tests/installer_cow_test.mjs
import { readFileSync } from "node:fs";
import vm from "node:vm";

const src = readFileSync("tools/make_dev_installer.py", "utf8");
const code = src.match(/POLKA_STEP = """([\s\S]*?)"""/)[1];
let failed = 0;
const ok = (c, what) => { console.log(`${c ? "ok  " : "FAIL"} ${what}`); if (!c) failed++; };

function run(writeS, imgLen, readUpTo) {
  let now = 0, timers = [], id = 0;
  const bar = { value: 0 };
  const ctx = {
    Date: { now: () => now }, Math,
    setInterval: (f, ms) => { timers.push({ id: ++id, f, ms, next: now + ms }); return id; },
    clearInterval: (i) => { timers = timers.filter((t) => t.id !== i); },
    $: () => bar, sayK: () => {}, log: () => {}, image: { length: imgLen }, writing: true,
  };
  vm.createContext(ctx);
  vm.runInContext(code + "\nthis.step = step;", ctx);
  const trace = [];
  const tick = (ms) => {
    const end = now + ms;
    while (now < end) {
      now += 10;
      for (const t of [...timers]) if (now >= t.next) { t.next += t.ms; t.f(); }
      trace.push([now, bar.value]);
    }
  };
  ctx.step("start"); tick(200);
  for (let n = 1; n <= 74; n++) { ctx.step("verify", n); tick(20); }
  ctx.step("loader"); tick(800);                                  // (the loader's restart: quiet, before any write)
  const blocks = Math.floor(readUpTo * imgLen / 512);
  for (let n = 0; n < blocks; n++) { ctx.step("write", n + 1, n * 512); tick(8); }
  tick(writeS * 1000);                                            // the flash write: not a word
  ctx.step("reboot"); tick(3000);
  ctx.step("done"); tick(2000);
  ctx.writing = false; tick(500);
  return trace;
}

for (const [w, r] of [[30, 0.92], [20, 0.97], [45, 0.9], [30, 1.0]]) {
  const tr = run(w, 600000, r);
  let maxJump = 0, maxStill = 0, still0 = null, moving = false;
  for (let i = 1; i < tr.length; i++) {
    const [t, v] = tr[i], pv = tr[i - 1][1];
    maxJump = Math.max(maxJump, v - pv);
    if (v > 45 * 0.5) moving = true;
    if (v !== pv || v >= 100) still0 = null; else if (still0 === null) still0 = t;
    if (moving && still0 !== null && v < 100) maxStill = Math.max(maxStill, t - still0);
  }
  const end = tr[tr.length - 1][1];
  ok(end === 100, `write ${w} s, read to ${r * 100} %: ends at 100 % (${end})`);
  ok(maxStill <= 1100, `  .. never stands still over ~1 s once moving (${maxStill} ms)`);
  ok(maxJump <= 5, `  .. never jumps more than 5 % at once (${maxJump.toFixed(2)} %)`);
}
console.log(failed ? `${failed} failed` : "ok: 0 failed");
process.exit(failed ? 1 : 0);
