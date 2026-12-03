"""Check one isolated --smoke-test-cadence-stall run (log and submit.csv)."""
import csv
import re
import sys
from pathlib import Path


def check(directory):
    log, = directory.glob("LLCV-TestProfile-*/logs/smoke-test.log")
    # Only ASCII diagnostic records are needed, regardless of Windows locale.
    diagnostic = log.read_bytes().replace(b"\x00", b"")
    markers = re.findall(rb"\[cadence-fallback\] arrival=(\d+) fps=(\d+) age=(\d+) injected=(\d+)", diagnostic)
    with (directory / "submit.csv").open(newline="") as trace:
        rows = {int(r["arrival_us"]): r for r in csv.DictReader(trace)}
    midpoints = {a: int(r["fps"]) for a, r in rows.items() if int(r["generated_end_us"])}
    for a in midpoints:
        r = rows[a]
        if midpoints[a] not in (30, 60) or not 0 <= int(r["generated_begin_us"]) - a < 8333 or int(r["original_end_us"]):
            raise ValueError(f"unexpected, expired or double Present at {a}")
    injected = {30: [], 60: []}
    for arrival, fps, age, forced in markers:
        a = int(arrival)
        r = rows[a]
        if (r["state"] != "ready" or int(r["fps"]) != int(fps)
                or not int(r["decision_us"]) <= a + int(age) <= int(r["original_begin_us"])
                or not int(r["original_end_us"]) or int(r["generated_begin_us"])):
            raise ValueError(f"ready midpoint did not fall back to its own original at {a}")
        if int(forced):
            if int(age) < 8333:
                raise ValueError(f"injected stall did not cross the deadline at {a}")
            injected[int(fps)].append(a)
    for rate, arrivals in injected.items():
        if not arrivals or not any(a > arrivals[0] and f == rate for a, f in midpoints.items()):
            raise ValueError(f"missing {rate} fps stall or subsequent recovery")
    summary = re.search(rb"\[rife-live\] generated=(\d+) late=(\d+)", diagnostic)
    if not summary or int(summary[1]) != len(midpoints) or int(summary[2]) < len(markers):
        raise ValueError("Present trace and session counters disagree")
    print(f"{directory.name}: injected 30fps={len(injected[30])}, 60fps={len(injected[60])}; "
          f"original fallbacks={len(markers)}, generated={len(midpoints)}, late={int(summary[2])}")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit("usage: CheckVfgCadenceFallback.py RUN_DIRECTORY [...]")
    for argument in sys.argv[1:]:
        check(Path(argument))
