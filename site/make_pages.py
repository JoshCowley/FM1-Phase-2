#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0
"""Build the GitHub Pages site (the gh-pages branch): a front page, the browser installer and the firmware download.

  python3 site/make_pages.py FM1BASE PKG VERSION OUT

  FM1BASE  a checkout of github.com/charlesvestal/fm1-base (its web/installer.html, fm1ports.js, fm1pkg.js and
           fm1ota.js make the installer: MPL-2.0, Charles Vestal and Leo Kuroshita / Hügelton Instruments)
  PKG      the .fwsc package the installer writes
  VERSION  the version shown on the pages
  OUT      the folder to write (emptied first); push its contents to the gh-pages branch

Reads site/site.json (name, repo, credits, file stem, extra folders to copy) and site/index.html (the front page,
with {{VERSION}}, {{PKG}}, {{SHA256}}, {{PRODUCT}} and {{BYTES}} filled in).
"""
import hashlib
import json
import re
import shutil
import sys
from pathlib import Path

BLOCKS, BLK, KEEP = 20, 0x30, 0x2F
HERE = Path(__file__).resolve().parent
REPO = HERE.parent


def product_of(raw):
    """the package identity: one marker byte after each of the first 20 blocks (fm1-base's fm1pkg.js productOf)"""
    return "".join(chr((m - i - 1) & 0xFF) for i in range(BLOCKS) if (m := raw[i * BLK + KEEP]) != 0x7D)


def strip_module(src):
    """an ES module's text as plain script (no export, no import), to inline it in the page"""
    src = re.sub(r"^export\s+", "", src, flags=re.M)
    return re.sub(r"^import .*?;\n", "", src, flags=re.M)


def main(fm1base, pkg, version, out):
    fm1base, pkg, out = Path(fm1base), Path(pkg), Path(out)
    conf = json.loads((HERE / "site.json").read_text(encoding="utf-8"))
    raw = pkg.read_bytes()
    product = product_of(raw)
    if not product.startswith(conf["id_prefix"]):
        sys.exit(f"{pkg}: identity {product!r} is not this firmware's ({conf['id_prefix']}...)")
    if b"FELUCCA-LOADER-1" not in raw:
        sys.exit(f"{pkg}: no update loader in it: not an installable package")
    sha = hashlib.sha256(raw).hexdigest()
    name = f"{conf['stem']}-{re.sub(r'[^A-Za-z0-9.-]', '-', version)}.fwsc"

    if out.exists():
        for p in out.iterdir():
            if p.name == ".git":
                continue
            shutil.rmtree(p) if p.is_dir() else p.unlink()
    (out / "install").mkdir(parents=True, exist_ok=True)
    (out / "firmware").mkdir(exist_ok=True)
    shutil.copy(pkg, out / "firmware" / name)
    (out / "firmware" / "SHA256SUMS").write_text(f"{sha}  {name}\n", encoding="utf-8")
    shutil.copy(REPO / "LICENSE", out / "firmware" / "LICENSE.txt")
    for extra in conf.get("firmware_extra", []):
        shutil.copy(REPO / extra, out / "firmware" / Path(extra).name)

    # the installer: fm1-base's page, its three libraries inlined, this package's metadata
    web = fm1base / "web"
    html = (web / "installer.html").read_text(encoding="utf-8")
    lib = "\n".join(strip_module((web / f).read_text(encoding="utf-8")) for f in ("fm1ports.js", "fm1pkg.js", "fm1ota.js"))
    meta = json.dumps({"version": version, "product": product, "pkg": "../firmware/" + name,
                       "backup": False, "res": None, "boot": None})
    for mark in ("/*LIB*/", "/*META*/", "/*APP*/"):
        if html.count(mark) != 1:
            sys.exit(f"{web / 'installer.html'}: expected {mark} once")
    repo = conf["repo"]
    for key, val in (("RES", conf["name"] + "'s data"), ("RES_JA", conf["name"] + " のデータ"),
                     ("NAME", conf["name"]), ("REPO", repo), ("REPO_SHORT", re.sub(r"^https?://", "", repo)),
                     ("LICENSE", "GPL-3.0"), ("CREDITS", " " + conf["credits"])):
        html = html.replace("{{" + key + "}}", val)
    html = html.replace("/*LIB*/", lib).replace("/*META*/", meta).replace("/*APP*/", "null")
    left = sorted(set(re.findall(r"\{\{[A-Z_]+\}\}", html)))
    if left:
        sys.exit(f"installer: {' '.join(left)} not filled in")
    (out / "install" / "index.html").write_text(html, encoding="utf-8")
    fonts = web / "fonts"
    if fonts.is_dir():
        shutil.copytree(fonts, out / "fonts", dirs_exist_ok=True)

    # the front page
    page = (HERE / "index.html").read_text(encoding="utf-8")
    for key, val in (("VERSION", version), ("PKG", name), ("SHA256", sha), ("PRODUCT", product),
                     ("BYTES", f"{len(raw):,}")):
        page = page.replace("{{" + key + "}}", val)
    (out / "index.html").write_text(page, encoding="utf-8")
    if (HERE / "img").is_dir():
        shutil.copytree(HERE / "img", out / "img", dirs_exist_ok=True)

    # folders copied as they are (the manual, the browser prototype)
    for src, dst in conf.get("copy", {}).items():
        shutil.copytree(REPO / src, out / dst, dirs_exist_ok=True)
    (out / ".nojekyll").write_text("")
    print(f"site: {out}: index.html, install/ ({product}), firmware/{name} ({len(raw)} B, sha256 {sha[:12]}...)")


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    main(*sys.argv[1:5])
