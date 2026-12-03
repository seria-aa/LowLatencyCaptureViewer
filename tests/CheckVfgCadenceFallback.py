"""Check isolated VFG auto-cadence deadline tests (log and submit.csv)."""
import csv
import re
import sys
from pathlib import Path


def check(directory):
    log, = directory.glob("LLCV-TestProfile-*/logs/smoke-test.log")
    # Only ASCII diagnostic records are needed, regardless of Windows locale.
    diagnostic = log.read_bytes().replace(b"\x00", b"")
    negotiated = re.search(rb"connected layout verified: [^\r\n]+ @ (59|60|119|120)\b", diagnostic)
    if not negotiated:
        raise ValueError("missing negotiated 60/120 Hz capture rate")
    capture_fps = 60 if int(negotiated[1]) <= 60 else 120

    def budget(fps):
        return 1_000_000 // max(capture_fps, 2 * fps)

    markers = re.findall(rb"\[cadence-fallback\] arrival=(\d+) fps=(\d+) age=(\d+) injected=(\d+)", diagnostic)
    with (directory / "submit.csv").open(newline="") as trace:
        rows = {int(r["arrival_us"]): r for r in csv.DictReader(trace)}
    midpoints = {a: int(r["fps"]) for a, r in rows.items() if int(r["generated_end_us"])}
    for a in midpoints:
        r = rows[a]
        fps = midpoints[a]
        original = int(r["original_begin_us"])
        native60 = capture_fps == fps == 60
        if (fps not in (30, 60) or not 0 <= int(r["generated_begin_us"]) - a < budget(fps)
                or (original and (not native60 or original < int(r["generated_end_us"])))):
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
            if int(age) < budget(int(fps)):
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


def check_vsync_original(directory):
    log, = directory.glob("LLCV-TestProfile-*/logs/smoke-test.log")
    diagnostic = log.read_bytes().replace(b"\x00", b"")
    with (directory / "submit.csv").open(newline="") as trace:
        rows = {int(r["arrival_us"]): r for r in csv.DictReader(trace)}
    injected = [int(x) for x in re.findall(rb"\[cadence-original-stall\] arrival=(\d+)", diagnostic)]
    if not injected:
        raise ValueError("missing VSync original-slot stalls")

    recovered = [arrival for arrival, r in rows.items() if r["fps"] == "60"
                 and int(r["generated_end_us"]) and int(r["original_end_us"])]
    for arrival in injected:
        row = rows[arrival]
        if row["fps"] != "60" or not int(row["generated_end_us"]):
            raise ValueError(f"no 60→120 midpoint before the injected stall at {arrival}")
        if int(row["original_begin_us"]) or int(row["original_end_us"]):
            raise ValueError(f"expired VSync original submitted at {arrival}")
        if not any(0 < x - arrival <= 250_000 for x in recovered):
            raise ValueError(f"no prompt VSync recovery after the expired original at {arrival}")
    for arrival in recovered:
        if int(rows[arrival]["original_begin_us"]) - arrival >= 16_666:
            raise ValueError(f"late VSync original at {arrival}")
    print(f"{directory.name}: skipped all {len(injected)} expired originals; "
          f"recovered within 250 ms each time")


if __name__ == "__main__":
    args = sys.argv[1:]
    checker = check_vsync_original if args[:1] == ["--vsync-original"] else check
    if checker == check_vsync_original:
        args = args[1:]
    if not args:
        sys.exit("usage: CheckVfgCadenceFallback.py [--vsync-original] RUN_DIRECTORY [...]")
    for argument in args:
        checker(Path(argument))
