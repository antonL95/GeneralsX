import argparse
import csv
import re
from collections import Counter
from pathlib import Path


SITES = {"dx8polygonrenderer.h": "mesh", "sortingrenderer.cpp": "sorted"}
ROUTE = re.compile(r"TEST layer-live-fixed frame=(\d+) mesh=(\d+) sorted=(\d+) fallback=(\d+)\s*$")


def sampled_frames(directory):
    coverage = directory / "coverage.tsv"
    if not coverage.is_file():
        return None
    with coverage.open(encoding="utf-8", newline="") as stream:
        return {
            frame
            for row in csv.DictReader(stream, delimiter="\t")
            for frame in range(int(row["first_sample"]), int(row["last_sample"]) + 1)
        }


def legacy_counts(directory, samples):
    with (directory / "draw-sources.tsv").open(encoding="utf-8", newline="") as stream:
        rows = csv.DictReader(stream, delimiter="\t")
        return Counter(
            SITES[name]
            for row in rows
            if row["label"] == "world" and (samples is None or int(row["frame"]) in samples)
            and (name := row["file"].replace("\\", "/").rsplit("/", 1)[-1]) in SITES
        )


def route_counts(directory, samples):
    routed = Counter()
    with (directory / "session.log").open(encoding="utf-8", errors="replace") as stream:
        for line in stream:
            if match := ROUTE.fullmatch(line):
                frame, mesh, sorted_draws, fallback = map(int, match.groups())
                if samples is None or frame in samples:
                    routed["mesh"] += mesh
                    routed["sorted"] += sorted_draws
                routed["fallback"] += fallback
    return routed


def main():
    parser = argparse.ArgumentParser(description="Check the live fixed function mesh route")
    parser.add_argument("directory", type=Path, nargs="+")
    args = parser.parse_args()
    failed = False
    for directory in args.directory:
        samples = sampled_frames(directory)
        legacy = legacy_counts(directory, samples)
        routed = route_counts(directory, samples)
        print(f"{directory.name}: DXVK mesh={legacy['mesh']} sorted={legacy['sorted']}, "
              f"layer mesh={routed['mesh']} sorted={routed['sorted']} fallback={routed['fallback']}")
        if legacy["mesh"] or legacy["sorted"] or routed["fallback"]:
            failed = True
        if not routed["mesh"] or not routed["sorted"]:
            failed = True
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
