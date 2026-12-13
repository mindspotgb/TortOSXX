"""Copies of GitHub's real answer for the latest release, each changed in one
way, and zips for the extractor, good and bad.

    python3 mkfixtures.py <fixtures dir> <out dir>
"""
import copy
import json
import os
import sys
import zipfile

real_dir, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
real = json.load(open(os.path.join(real_dir, "releases-latest-2.4.0-h700.json")))
SHA = real["assets"][0]["digest"].split(":", 1)[1]
OTHER = "0" * 64


def release(version, sha=SHA, body_sha=None):
    r = copy.deepcopy(real)
    r["tag_name"] = "v" + version
    a = r["assets"][0]
    a["name"] = "TortOSXX-%s.zip" % version
    a["browser_download_url"] = (
        "https://github.com/mindspotgb/TortOSXX/releases/download/v%s/TortOSXX-%s.zip"
        % (version, version))
    a["digest"] = "sha256:" + sha
    r["body"] = r["body"].replace(SHA, body_sha or sha)
    return r


def put(name, r):
    with open(os.path.join(out, name), "w") as f:
        json.dump(r, f)


put("newer.json", release("2.5.1-h700"))
put("notes-mismatch.json", release("2.5.1-h700", body_sha=OTHER))
r = release("2.5.1-h700")
r["body"] = r["body"].replace("**SHA-256:**", "SHA-256:")
put("notes-missing.json", r)
r = release("2.5.1-h700")
r["body"] += "\n\n**SHA-256:** `%s`\n" % OTHER
put("notes-two-differ.json", r)
r = release("2.5.1-h700")
del r["assets"][0]["digest"]
put("no-digest.json", r)
r = release("2.5.1-h700")
r["prerelease"] = True
put("prerelease.json", r)
r = release("2.5.1-h700")
r["draft"] = True
put("draft.json", r)
put("other-suffix.json", release("2.5.1-brick"))
put("no-suffix.json", release("2.5.1"))
r = release("2.5.1-h700")
r["assets"][0]["name"] = "TortOS-v2.5.1-h700-rg35xxh.img.xz"
put("wrong-asset.json", r)
r = release("2.5.1-h700")
r["assets"][0]["browser_download_url"] = r["assets"][0]["browser_download_url"].replace("https:", "http:")
put("http-url.json", r)
r = release("2.5.1-h700")
r["body"] = r["body"].replace(SHA, SHA.upper())
put("upper-notes.json", r)


# ---- zips ----
def raw_zip(name, entries):
    """entries: (name, data, unix mode or None). Names written as given."""
    with zipfile.ZipFile(os.path.join(out, name), "w", zipfile.ZIP_DEFLATED) as z:
        for n, data, mode in entries:
            zi = zipfile.ZipInfo(n)
            zi.create_system = 3
            zi.compress_type = zipfile.ZIP_DEFLATED
            if mode is not None:
                zi.external_attr = mode << 16
            z.writestr(zi, data)


big = bytes((i * 7919) % 251 for i in range(3 * 1024 * 1024))
raw_zip("good.zip", [
    ("TortOS/", b"", 0o40755),
    ("TortOS/VERSION", b"2.5.1-h700\n", 0o100644),
    ("TortOS/tortosxx.elf", b"\x7fELF" + big, 0o100755),
    ("TortOS/bezels/GB.png", b"png", 0o100644),
    ("System/launch_frontend.sh", b"#!/bin/sh\n", 0o100755),
    ("README - How to install.txt", b"read me\n", 0o100644),
    ("empty.txt", b"", 0o100644),
])
with zipfile.ZipFile(os.path.join(out, "stored.zip"), "w", zipfile.ZIP_STORED) as z:
    z.writestr("a/b/c.txt", b"stored data\n")

for name, bad in [
    ("evil-dotdot.zip", "TortOS/../../etc/passwd"),
    ("evil-abs.zip", "/etc/passwd"),
    ("evil-backslash.zip", "TortOS\\..\\x"),
    ("evil-dot.zip", "TortOS/./x"),
    ("evil-empty-part.zip", "TortOS//x"),
    ("evil-colon.zip", "C:/x"),
    ("evil-dotdot-end.zip", "TortOS/.."),
    ("evil-control.zip", "TortOS/a\nb"),
]:
    raw_zip(name, [("TortOS/ok.txt", b"fine", 0o100644), (bad, b"pwned", 0o100644)])
raw_zip("evil-symlink.zip", [("TortOS/link", b"/etc/passwd", 0o120777)])

# A file whose CRC is wrong: written good, then one byte of its data flipped.
raw_zip("bad-crc.zip", [("TortOS/x.txt", b"hello hello hello hello", 0o100644)])
p = os.path.join(out, "bad-crc.zip")
data = bytearray(open(p, "rb").read())
with zipfile.ZipFile(p) as z:
    zi = z.getinfo("TortOS/x.txt")
    off = zi.header_offset + 30 + len(zi.filename.encode()) + len(zi.extra)
data[off + 1] ^= 0xff
open(p, "wb").write(bytes(data))
open(os.path.join(out, "not-a-zip.zip"), "wb").write(b"PK\x03\x04 nothing more")
