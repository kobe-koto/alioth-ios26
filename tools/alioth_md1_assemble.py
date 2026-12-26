#!/usr/bin/env python3
"""Assemble Alioth's md1 root (the K90 v0.3.4 release root + files made from the local 23G90 IPSW).

  alioth_md1_assemble.py RELEASE_DIR IPSW_DIR INIT OUT_DIR

RELEASE_DIR  extracted hackios-k90-v0.3.4 (root/, local-files.plist, manifest.json, tools/)
IPSW_DIR     os.dmg / systemos.dmg / appos.dmg of iPhone18,3 23G90, decrypted (local only)
INIT         Alioth's own init (built with alioth_init_patch.py); replaces the release's sbin/init

Recipes kind copy/plist/cache/skeleton are made from the IPSW and checked against the release's
SHA-256. K90 firmware recipes are left out (Alioth has no such hardware; nothing is read from the
phone), and CommCenter stays Apple's (K90 patches it for its own baseband). Writes OUT_DIR/root and
OUT_DIR/md1.apfs. The output holds Apple files: keep it local, never commit or publish it.
"""
import os
import plistlib
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REL, IPSW, INIT, OUT = (Path(a) for a in sys.argv[1:5])
AIR = Path(sys.argv[5]) if len(sys.argv) > 5 else None
sys.path.insert(0, str(REL / "tools/release"))
import localfiles  # noqa: E402

USERLAND = Path("/tmp/ref/anarhiangoodman_hackios-xnu-userland")
manifest = __import__("json").loads((REL / "manifest.json").read_text())
recipes = plistlib.loads((REL / "local-files.plist").read_bytes())["files"]
skip = {"firmware", "commcenter"}
want = [r for r in recipes if r["kind"] not in skip]

with tempfile.TemporaryDirectory(prefix="md1-") as tmp:
    work = Path(tmp)
    refs = {r["from"] for r in want if "from" in r}
    ios = {}
    for vol in ("os", "systemos", "appos"):
        paths = sorted({ref.split(":", 1)[1] for ref in refs if ref.startswith(vol + ":")})
        if not paths:
            continue
        lst = work / f"{vol}.list"
        lst.write_text("".join(p + "\n" for p in paths))
        subprocess.run(["7z", "x", "-y", "-bso0", "-bsp0", str(IPSW / f"{vol}.dmg"), f"-o{work / vol}", f"@{lst}"],
                       check=True)
        for p in paths:
            f = work / vol / p
            if not f.is_file():
                sys.exit(f"{vol}.dmg has no {p}")
            ios[f"{vol}:{p}"] = f
    slt = work / "var.slt"
    with open(slt, "w") as o:
        subprocess.run(["7z", "l", "-slt", str(IPSW / "os.dmg"), "private/var/*"], stdout=o,
                       stderr=subprocess.DEVNULL, check=True)
    skeleton = subprocess.run([sys.executable, str(USERLAND / "ios26/full-system.py"), "skeleton", str(slt)],
                              capture_output=True, text=True, check=True).stdout

    root = OUT / "root"
    if root.exists():
        shutil.rmtree(root)
    root.mkdir(parents=True)
    by_path = {r["path"]: r for r in recipes}
    entries = manifest["root"]["entries"]
    for rel, kind, mode, target in entries:
        dest = root / rel
        if kind == "dir":
            dest.mkdir()
        elif kind == "link":
            os.symlink(target, dest)
        elif rel not in by_path:
            shutil.copyfile(REL / "root" / rel, dest)
    jobs_dir = root / "LaunchDaemons"
    for r in sorted(want, key=lambda r: r["kind"] == "cache"):
        jobs = {p.name: p.read_bytes() for p in jobs_dir.glob("*.plist")} if r["kind"] == "cache" else {}
        data = localfiles.make(r, lambda ref: ios[ref].read_bytes(), skeleton, jobs, None)
        (root / r["path"]).write_bytes(data)
    for r in recipes:
        if r["kind"] == "firmware":
            (root / r["path"]).write_bytes(b"")
    # (commcenter: K90's patched lib/CommCenter is left out; Apple's own runs from the system volume)
    shutil.copyfile(INIT, root / "sbin/init")
    for rel, kind, mode, _ in reversed(entries):
        if kind != "link" and (root / rel).exists():
            os.chmod(root / rel, mode)
    os.chmod(root / "sbin/init", 0o755)
    # softpipe (rwa_software=1): a rebuilt libannibaleair (alioth_air_build.sh, the 5th argument)
    # when there is one; otherwise the shipped one with PIPE_BIND_SHARED kept off, re-hashed
    air = str(root / "lib/libannibaleair.dylib")
    here = Path(__file__).resolve().parent
    if AIR:
        shutil.copyfile(AIR, air)
        os.chmod(air, 0o644)
    else:
        subprocess.run([sys.executable, str(here / "alioth_air_noshared.py"), air], check=True)
        subprocess.run([sys.executable, str(here / "alioth_macho_rehash.py"), air], check=True)
    subprocess.run([sys.executable, "-P", str(USERLAND / "tools/apfs/mkapfs.py"), "-z", "--plain", "fw",
                    "-o", str(OUT / "md1.apfs"), f"{manifest['volume']}={root}"],
                   env={**os.environ, "PYTHONPATH": str(USERLAND / "tools/apfs")}, check=True)
print(f"{OUT / 'md1.apfs'}: {(OUT / 'md1.apfs').stat().st_size} bytes, {len(want)} recipes made from the IPSW")
