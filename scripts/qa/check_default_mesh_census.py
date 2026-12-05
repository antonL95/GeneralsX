import argparse
import csv
import re
from collections import Counter
from pathlib import Path


RETAIL_MESH_PROGRAMS = {
    ("8f1b36c2ae9f5a8f", "40ec819135695273"),
    ("fbcb3d912fbf0e49", "9a574258701e7056"),
    ("e7bb5f6c3e3d814a", "327c3e79791c45cd"),
    ("13ecedf784e880a4", "821d46b0c0b26129"),
}
ROUTES = {"dipup": "immediate", "dip": "sorted"}
SUBMISSION = re.compile(
    r"TEST layer-retail-mesh frame=(\d+) immediate=(\d+) sorted=(\d+) "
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
            if (row["vs"], row["ps"]) in RETAIL_MESH_PROGRAMS:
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


def sampled_frames(path):
    with path.open(newline="") as stream:
        return {
            frame
            for row in csv.DictReader(stream, delimiter="\t")
            for frame in range(int(row["first_sample"]), int(row["last_sample"]) + 1)
        }


def main():
    parser = argparse.ArgumentParser(description="Check live Metal retail mesh replacement")
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("log", type=Path)
    parser.add_argument("first_frame", nargs="?", type=int)
    parser.add_argument("last_frame", nargs="?", type=int)
    parser.add_argument("--coverage", type=Path)
    args = parser.parse_args()
    if args.coverage:
        if args.first_frame is not None or args.last_frame is not None:
            parser.error("use either --coverage or a frame interval")
        frames = sampled_frames(args.coverage)
    elif args.first_frame is not None and args.last_frame is not None and args.first_frame <= args.last_frame:
        frames = set(range(args.first_frame, args.last_frame + 1))
    else:
        parser.error("supply an increasing frame interval or --coverage")
    if not frames:
        parser.error("no sampled frames")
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
