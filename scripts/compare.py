#!/usr/bin/env python3
"""Compares builds of LeanBook on one running emulator, in turns.

    scripts/compare.py --folder measure --build before --build again --build after

The folder holds, for each build NAME, NAME.apk (a release build whose
application id ends in .NAME, so that all are installed at once),
NAME-inspect (leanbook-inspect for the emulator) and the test APK that serves
the books, tests.apk, with thousand-pages.epub for the core. "before" and
"again" are two builds of the same code, so their difference is the noise.
Every round starts each build once for each book, in another order.

It measures, on the emulator and not on a phone:

- a cold start to a small book drawn, and to the book with the biggest
  pictures drawn (reportFullyDrawn, from the system's own log);
- Find with no match over the 1,000-page book, in the core alone;
- the PSS of the app and the WebView's renderer with the biggest book open;
- on the way, each step the app logs.
"""

import argparse
import itertools
import pathlib
import random
import re
import statistics
import subprocess
import sys
import time

PACKAGE = "io.github.abooodbah.leanbook"
BOOKS = f"content://{PACKAGE}.books/file/"
NO_MATCH = "no such words here"
STEPS = ("webview created", "book opened", "reader ready", "rendered", "page loaded")


def adb(*command, check=True):
    run = subprocess.run(["adb", *command], capture_output=True, text=True, timeout=180)
    if check and run.returncode != 0:
        raise SystemExit(f"adb {' '.join(command)}: {run.stdout} {run.stderr}")
    return run.stdout.replace("\r", "")


def milliseconds(text):
    match = re.fullmatch(r"\+(?:(\d+)s)?(\d+)ms", text)
    return int(match.group(1) or 0) * 1000 + int(match.group(2))


class Build:
    def __init__(self, name):
        self.name = name
        self.package = f"{PACKAGE}.{name}"
        self.steps = {}


def start(build, book, limit=60):
    """Milliseconds from a cold start until the book is drawn."""
    adb("shell", "am", "force-stop", build.package)
    adb("logcat", "-c")
    adb("shell", "am", "start-activity", "-W", "-n", f"{build.package}/{PACKAGE}.MainActivity",
        "-a", "android.intent.action.VIEW", "-d", BOOKS + book, "-t", "application/epub+zip",
        "--grant-read-uri-permission")
    deadline = time.monotonic() + limit
    while time.monotonic() < deadline:
        log = adb("logcat", "-d")
        drawn = re.search(rf"Fully drawn {re.escape(build.package)}/\S+: (\+[0-9a-z]+)", log)
        if drawn:
            for name, value in re.findall(r"LeanBookTiming: phase (.+) (\d+) ms", log):
                if name in STEPS:
                    build.steps.setdefault((book, name), []).append(float(value))
            return float(milliseconds(drawn.group(1)))
        time.sleep(0.2)
    raise SystemExit(f"{build.name}: {book} was not drawn: {log[-2000:]}")


def memory(build, book):
    start(build, book)
    time.sleep(6)
    own = re.search(r"TOTAL PSS:\s+(\d+)", adb("shell", "dumpsys", "meminfo", build.package))
    listing = adb("shell", "dumpsys", "meminfo").split("Total PSS by process:")[1].split("\n\n")[0]
    renderer = sum(int(value.replace(",", "")) for value in re.findall(r"([\d,]+)K: \S*sandboxed_process", listing))
    adb("shell", "am", "force-stop", build.package)
    if not own or not renderer:
        raise SystemExit(f"{build.name}: no memory figures")
    return (int(own.group(1)) + renderer) / 1024


def find(build):
    output = adb("shell", f"/data/local/tmp/{build.name}-inspect /data/local/tmp/thousand-pages.epub "
                          f"--find '{NO_MATCH}' 2>&1")
    took = re.search(r"find took ([\d.]+) ms", output)
    if not took or '"results":[]' not in output:
        raise SystemExit(f"{build.name}: the search failed: {output[-800:]}")
    return float(took.group(1))


def change(before, after):
    """The change of the median in percent, and its 95% range over resampled rounds."""
    generator = random.Random(20261230)
    shifts = []
    for _ in range(4000):
        picked = [generator.randrange(len(before)) for _ in before]
        shifts.append(100 * (statistics.median(after[i] for i in picked) / statistics.median(before[i] for i in picked) - 1))
    shifts.sort()
    return f"{100 * (statistics.median(after) / statistics.median(before) - 1):+.1f}% ({shifts[100]:+.1f} to {shifts[-101]:+.1f})"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--folder", required=True, type=pathlib.Path)
    parser.add_argument("--build", action="append", required=True)
    parser.add_argument("--rounds", type=int, default=24)
    parser.add_argument("--memory-rounds", type=int, default=9)
    args = parser.parse_args()
    builds = [Build(name) for name in args.build]
    adb("install", "-r", str(args.folder / "tests.apk"))
    adb("push", str(args.folder / "thousand-pages.epub"), "/data/local/tmp/")
    for build in builds:
        adb("install", "-r", str(args.folder / f"{build.name}.apk"))
        # Each build is compiled the same way, so none gains from an earlier start.
        adb("shell", "cmd", "package", "compile", "-m", "speed", "-f", build.package)
        adb("push", str(args.folder / f"{build.name}-inspect"), "/data/local/tmp/")
        adb("shell", "chmod", "755", f"/data/local/tmp/{build.name}-inspect")
    measures = [
        ("Small book drawn", "ms", args.rounds, lambda build: start(build, "small.epub")),
        ("Biggest book drawn", "ms", args.rounds, lambda build: start(build, "image-heavy.epub")),
        ("Find with no match, 1,000-page book, core alone", "ms", args.rounds, find),
        ("PSS with the biggest book, app and renderer", "MiB", args.memory_rounds,
         lambda build: memory(build, "image-heavy.epub")),
    ]
    # Two starts of each build that are not counted.
    for build in builds:
        for book in ("small.epub", "image-heavy.epub"):
            start(build, book)
        build.steps.clear()
    orders = list(itertools.permutations(builds))
    rows = []
    for title, unit, rounds, measure in measures:
        values = {build.name: [] for build in builds}
        for number in range(rounds):
            for build in orders[number % len(orders)]:
                values[build.name].append(measure(build))
        rows.append((title, unit, rounds, values))
        print(f"[compare] {title}: {values}", file=sys.stderr, flush=True)
        if measure is find:
            continue
        for book, name in list(builds[0].steps):
            if unit == "ms":
                rows.append((f"On the way: {name}, {book}", unit, rounds,
                             {build.name: build.steps.get((book, name), []) for build in builds}))
        for build in builds:
            build.steps.clear()
    print("| Measure (API 34 emulator) | Rounds | " + " | ".join(f"{b.name}, median (range)" for b in builds) + " | " +
          " | ".join(f"{b.name}, change (95% range)" for b in builds[1:]) + " |")
    print("| --- " * (1 + 2 * len(builds)) + "|")
    for title, unit, rounds, values in rows:
        cells = [title, str(rounds)]
        for build in builds:
            own = values[build.name]
            cells.append(f"{statistics.median(own):.1f} {unit} ({min(own):.1f} to {max(own):.1f})" if own else "none")
        first = values[builds[0].name]
        for build in builds[1:]:
            own = values[build.name]
            cells.append(change(first, own) if own and len(own) == len(first) else "not compared")
        print("| " + " | ".join(cells) + " |")


if __name__ == "__main__":
    main()
