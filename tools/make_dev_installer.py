#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Make a one-file installer page for a test build: the web installer (web/index_pkg.html) with the
package inside it, so it opens straight from the downloaded folder (no server, no hosting).

  tools/make_dev_installer.py build/felucca.fwsc LABEL OUT.html

LABEL is shown as the version on the page (e.g. the commit). Open OUT.html in Chrome or Edge.
"""
import base64
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "web"))
import make_site  # noqa: E402  (same page, same checks as the published installer)

REBRAND = [
    ("<title>Felucca</title>", "<title>Polka-FM installer</title>"),
    ("<h1>Felucca</h1>", "<h1>Polka-FM</h1>"),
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
    Path(out).write_text(html, encoding="utf-8")
    print(f"installer: {out} ({len(html)} B), {label}, {product}")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:4])
