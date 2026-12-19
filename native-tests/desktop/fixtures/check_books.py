#!/usr/bin/env python3
"""Writes the test books with make_books.py, opens each with
leanbook-inspect and checks what the core reports.

    python3 tests/fixtures/check_books.py PATH/TO/leanbook-inspect WORK_DIR

These books are made by Python's zipfile, not by the C++ test helper, so
they also check that the core reads archives written by another tool.
"""

from __future__ import annotations

import json
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent

# name: expected fields in the report. "notices" lists notices that must be
# present; "spine" and "contents" are counts.
EXPECTED: dict[str, dict] = {
    "small": {"ok": True, "version": 3, "title": "The Lantern Keeper", "creator": "Mara Quill",
              "language": "en", "cover": "OEBPS/Images/cover.png", "spine": 5, "contents": 4},
    "thousand-pages": {"ok": True, "spine": 55, "contents": 55},
    "image-heavy": {"ok": True, "spine": 4, "contents": 4},
    "epub2-ncx": {"ok": True, "version": 2, "title": "Letters from the Orchard", "contentsFromSpine": False,
                  "contents": 3},
    "arabic-rtl": {"ok": True, "language": "ar", "direction": "rtl", "title": "حديقة الفانوس"},
    "japanese-vertical": {"ok": True, "language": "ja", "direction": "rtl", "title": "灯台守の手紙"},
    "chinese": {"ok": True, "language": "zh-CN", "direction": "default", "title": "果园来信"},
    "no-contents": {"ok": True, "contentsFromSpine": True, "contents": 3, "notices": ["contents-from-spine"]},
    "broken-chapter": {"ok": True, "spine": 3},
    "paths": {"ok": True, "spine": 2},
    "utf16": {"ok": True, "title": "Two Bytes at a Time", "spine": 2},
    "fixed-layout": {"ok": True, "fixedLayout": True, "notices": ["fixed-layout"]},
    "obfuscated-fonts": {"ok": True, "notices": ["obfuscated-fonts"]},
    "drm": {"ok": False, "errorCode": "drm"},
    "zip-bomb": {"ok": False, "errorCode": "compression-ratio"},
    "hostile": {"ok": True, "spine": 2},
    "cover-first": {"ok": True, "title": "The Glass Ferry", "spine": 4, "contents": 3, "linear": [False, True, True, True]},
}

# Parts read through the core: (book, archive path, check).
PARTS = [
    ("obfuscated-fonts", "OEBPS/Fonts/inked.otf", "equals obfuscated-fonts.otf"),
    ("paths", "OEBPS/Images/Odd Name.PNG", "is a PNG"),
    ("utf16", "OEBPS/Text/chapter-001.xhtml", "starts with a UTF-16 byte order mark"),
    ("broken-chapter", "OEBPS/Text/chapter-001.xhtml", "is returned unchanged"),
]


def main() -> int:
    inspect = Path(sys.argv[1])
    work = Path(sys.argv[2])
    subprocess.run([sys.executable, str(HERE / "make_books.py"), str(work)], check=True)
    failures = 0
    checks = 0

    def check(condition: bool, message: str) -> None:
        nonlocal failures, checks
        checks += 1
        if not condition:
            failures += 1
            print("FAIL " + message)

    for name, expected in EXPECTED.items():
        started = time.perf_counter()
        run = subprocess.run([str(inspect), str(work / f"{name}.epub")], capture_output=True)
        seconds = time.perf_counter() - started
        try:
            report = json.loads(run.stdout.decode("utf-8"))
        except ValueError:
            check(False, f"{name}: no JSON report (exit {run.returncode}): {run.stderr!r}")
            continue
        check(run.returncode == (0 if expected["ok"] else 1), f"{name}: exit status {run.returncode}")
        for key, value in expected.items():
            if key in ("spine", "contents"):
                check(len(report[key]) == value, f"{name}: {key} has {len(report[key])} entries, expected {value}")
            elif key == "linear":
                linear = [item.get("linear") for item in report["spine"]]
                check(linear == value, f"{name}: the spine's linear flags are {linear}, expected {value}")
            elif key == "notices":
                for notice in value:
                    check(notice in report["notices"], f"{name}: notice {notice} missing from {report['notices']}")
            else:
                check(report.get(key) == value, f"{name}: {key} is {report.get(key)!r}, expected {value!r}")
        if name == "zip-bomb":
            check(seconds < 2.0, f"zip-bomb: refusing took {seconds:.2f} s")

    for name, part, what in PARTS:
        run = subprocess.run([str(inspect), str(work / f"{name}.epub"), "--part", part], capture_output=True)
        check(run.returncode == 0, f"{name}: reading {part} failed: {run.stderr!r}")
        data = run.stdout
        if what == "equals obfuscated-fonts.otf":
            check(data == (work / "obfuscated-fonts.otf").read_bytes(), f"{name}: {part} was not restored")
        elif what == "is a PNG":
            check(data.startswith(b"\x89PNG"), f"{name}: {part} is not the picture")
        elif what == "starts with a UTF-16 byte order mark":
            check(data[:2] in (b"\xff\xfe", b"\xfe\xff"), f"{name}: {part} lost its byte order mark")
        elif what == "is returned unchanged":
            check(b"never closes." in data, f"{name}: {part} changed")

    # A path that climbs out of the archive is refused, not resolved.
    run = subprocess.run([str(inspect), str(work / "paths.epub"), "--part", "../outside.png"], capture_output=True)
    check(run.returncode == 1, "paths: a part outside the book was read")

    print(f"{checks} checks, {failures} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
