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
    counts = Counter()
    with (directory / "draw-sources.tsv").open(encoding="utf-8", newline="") as source_stream, \
            (directory / "drawlist.tsv").open(encoding="utf-8", newline="") as draw_stream:
        sources = csv.DictReader(source_stream, delimiter="\t")
        draws = csv.DictReader(draw_stream, delimiter="\t")
        for source, draw in zip(sources, draws, strict=True):
            if any(source[key] != draw[key] for key in ("frame", "seq", "label")):
                raise ValueError(f"{directory}: draw and source rows differ")
            if source["label"] != "world" or samples is not None and int(source["frame"]) not in samples:
                continue
            name = source["file"].replace("\\", "/").rsplit("/", 1)[-1]
            if name not in SITES:
                continue
            target = draw["rt"].rsplit("@", 1)[-1].partition("/")[0]
            scope = {"1024x768": "main", "512x512": "reflection"}.get(target, "other")
            counts[scope, SITES[name]] += 1
    return counts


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
    sorted_activity = 0
    for directory in args.directory:
        samples = sampled_frames(directory)
        legacy = legacy_counts(directory, samples)
        routed = route_counts(directory, samples)
        print(f"{directory.name}: DXVK main mesh={legacy['main', 'mesh']} sorted={legacy['main', 'sorted']}, "
              f"reflection mesh={legacy['reflection', 'mesh']} sorted={legacy['reflection', 'sorted']}, "
              f"other mesh={legacy['other', 'mesh']} sorted={legacy['other', 'sorted']}, "
              f"layer mesh={routed['mesh']} sorted={routed['sorted']} fallback={routed['fallback']}")
        if any(count for (scope, _), count in legacy.items() if scope != "reflection") or routed["fallback"]:
            failed = True
        if not routed["mesh"]:
            failed = True
        sorted_activity += routed["sorted"]
    return int(failed or not sorted_activity)


if __name__ == "__main__":
    raise SystemExit(main())
