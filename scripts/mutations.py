"""Mutation check: changes one load-bearing line at a time, runs the tests
that should notice, records the first failing test, and restores the file.

    python3 scripts/mutations.py mutations/reader.json jvm
    python3 scripts/mutations.py mutations/reader.json device   # needs an emulator

Each entry names a file, an exact text to replace (it must occur once), the
replacement, and which suite should catch it: "jvm", "device", or "script",
a shell test named by the entry ("script": "scripts/test-measure.sh") whose
failures are its "FAIL: " lines. A device entry may name "tests", a
comma-separated list of test classes, to run only those instead of the whole
instrumented suite. The result is a Markdown table on standard output."""

import json
import pathlib
import subprocess
import sys
import xml.etree.ElementTree as ElementTree

ROOT = pathlib.Path(__file__).resolve().parent.parent
SUITES = {
    "jvm": (["./gradlew", "--no-daemon", "-q", "testDebugUnitTest", "--rerun-tasks"],
            "app/build/test-results/testDebugUnitTest"),
    "device": (["./gradlew", "--no-daemon", "-q", ":app:connectedDebugAndroidTest"],
               "app/build/outputs/androidTest-results/connected"),
}


def script_failures(script):
    """Runs a shell test; its failed checks, or its exit status."""
    run = subprocess.run(["bash", script], cwd=ROOT, capture_output=True, text=True)
    name = pathlib.Path(script).name
    failed = [f"{name}: {line[6:]}" for line in (run.stdout + run.stderr).splitlines() if line.startswith("FAIL: ")]
    if not failed and run.returncode != 0:
        failed = [f"({name} exited with {run.returncode})"]
    return failed


def failures(results):
    found = []
    for path in sorted((ROOT / results).rglob("TEST-*.xml")):
        suite = ElementTree.parse(path).getroot()
        for case in suite.iter("testcase"):
            if case.find("failure") is not None or case.find("error") is not None:
                found.append(f"{(case.get('classname') or suite.get('name')).split('.')[-1]}.{case.get('name')}")
    return found


def main():
    entries = json.loads((ROOT / sys.argv[1]).read_text())
    wanted = sys.argv[2]
    # Optional: only the mutations with these names, separated by "|".
    only = set(filter(None, (sys.argv[3] if len(sys.argv) > 3 else "").split("|")))
    print("| Mutation | File | First failing test | Failing tests |")
    print("| --- | --- | --- | ---: |")
    for entry in entries:
        if entry["suite"] != wanted or (only and entry["name"] not in only):
            continue
        path = ROOT / entry["file"]
        original = path.read_text()
        if original.count(entry["old"]) != 1:
            print(f"| {entry['name']} | {entry['file']} | pattern not found once | - |", flush=True)
            continue
        if wanted == "script":
            path.write_text(original.replace(entry["old"], entry["new"]))
            try:
                failed = script_failures(entry["script"])
            finally:
                path.write_text(original)
            first = failed[0] if failed else "NOT CAUGHT"
            print(f"| {entry['name']} | `{entry['file'].split('/')[-1]}` | {first} | {len(failed)} |", flush=True)
            continue
        command, results = SUITES[wanted]
        if wanted == "device" and entry.get("tests"):
            classes = ",".join(f"io.github.abooodbah.leanbook.{name.strip()}" for name in entry["tests"].split(","))
            command = command + [f"-Pandroid.testInstrumentationRunnerArguments.class={classes}"]
        subprocess.run(["rm", "-rf", str(ROOT / results)])
        path.write_text(original.replace(entry["old"], entry["new"]))
        try:
            run = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
            failed = failures(results)
            if not failed and run.returncode != 0:
                failed = ["(build failed: " + run.stderr.strip().splitlines()[-1][:120] + ")"] if run.stderr.strip() else ["(build failed)"]
        finally:
            path.write_text(original)
        first = failed[0] if failed else "NOT CAUGHT"
        print(f"| {entry['name']} | `{entry['file'].split('/')[-1]}` | {first} | {len(failed)} |", flush=True)


main()
