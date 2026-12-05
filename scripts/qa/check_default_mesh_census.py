import argparse
import csv
import re
from collections import Counter
from pathlib import Path


DEFAULT_W3D_PROGRAM = ("8f1b36c2ae9f5a8f", "40ec819135695273")
ROUTES = {"dipup": "immediate", "dip": "sorted"}
SUBMISSION = re.compile(
    r"TEST layer-default-mesh frame=(\d+) immediate=(\d+) sorted=(\d+) "
    r"immediate_fallback=(\d+) sorted_fallback=(\d+)"
)


def draws(path, frames):
    counts = Counter()
    seen = set()
    with path.open(newline="") as stream:
        for row in csv.DictReader(stream, delimiter="\t"):
            frame = int(row["frame"])
            if frame not in frames:
                continue
            seen.add(frame)
            counts["all"] += 1
            if (row["vs"], row["ps"]) == DEFAULT_W3D_PROGRAM:
                counts[ROUTES[row["kind"]]] += 1
    if seen != frames:
        raise ValueError(f"{path} lacks draw records at frames {sorted(frames - seen)}")
    return counts


def submissions(path, frames):
    counts = Counter()
    seen = set()
    with path.open() as stream:
        for line in stream:
            match = SUBMISSION.fullmatch(line.rstrip())
            if not match:
                continue
            frame, immediate, sorted_draws, immediate_fallback, sorted_fallback = map(int, match.groups())
            if frame not in frames:
                continue
            if frame in seen:
                raise ValueError(f"{path} has multiple main-scene census rows for frame {frame}")
            seen.add(frame)
            counts.update(immediate=immediate, sorted=sorted_draws,
                          immediate_fallback=immediate_fallback, sorted_fallback=sorted_fallback)
    return counts, frames - seen


def main():
    parser = argparse.ArgumentParser(description="Check live Metal DefaultW3D replacement")
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("log", type=Path)
    parser.add_argument("first_frame", type=int)
    parser.add_argument("last_frame", type=int)
    args = parser.parse_args()
    if args.first_frame > args.last_frame:
        parser.error("first_frame must be at most last_frame")
    frames = set(range(args.first_frame, args.last_frame + 1))
    before = draws(args.baseline, frames)
    after = draws(args.candidate, frames)
    native, missing = submissions(args.log, frames)
    failures = []
    if missing:
        failures.append(f"missing native census at frames {sorted(missing)}")
    if after["all"] >= before["all"]:
        failures.append("total DXVK draws did not fall")
    print(f"DXVK total {before['all']} -> {after['all']}")
    for route in ROUTES.values():
        removed = before[route] - after[route]
        fallback = native[f"{route}_fallback"]
        print(f"{route} DXVK {before[route]} -> {after[route]}, Metal {native[route]}, fallback {fallback}")
        if removed <= 0 or native[route] != removed:
            failures.append(f"{route} needs a positive DXVK reduction matched by native submissions")
        if fallback:
            failures.append(f"{route} fell back to DXVK {fallback} times")
    if failures:
        parser.exit(1, "\n".join(failures) + "\n")


if __name__ == "__main__":
    main()
