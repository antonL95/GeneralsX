import argparse
import csv
from collections import Counter
from pathlib import Path


def read_rows(path, columns):
    with path.open(encoding="utf-8", newline="") as stream:
        reader = csv.DictReader(stream, delimiter="\t")
        if reader.fieldnames is None or not set(columns) <= set(reader.fieldnames):
            raise ValueError(f"{path}: expected columns {', '.join(columns)}")
        return list(reader)


def source_status(row):
    path, line = row["file"], int(row["line"])
    if path == "-" and line == 0:
        return "unresolved"
    if not path or path == "-" or line <= 0:
        raise ValueError(f"incomplete source site: {row}")
    return "resolved"


def inspect(directory):
    draw_keys = ("frame", "seq", "label")
    draws = read_rows(directory / "drawlist.tsv", draw_keys)
    sources = read_rows(directory / "draw-sources.tsv", (*draw_keys, "file", "line"))
    if [tuple(row[key] for key in draw_keys) for row in draws] != [
        tuple(row[key] for key in draw_keys) for row in sources
    ]:
        raise ValueError("the source rows do not match the legacy draws in order")
    creations = read_rows(directory / "creations.tsv",
                          ("frame", "label", "file", "line", "kind", "width", "height",
                           "depth", "levels", "bytes", "format", "hresult"))
    if not sources or not creations:
        raise ValueError("expected draw source and resource creation events")
    if not any(int(row["frame"]) == 0 for row in creations):
        raise ValueError("resource census missed startup")
    draw_counts = Counter(source_status(row) for row in sources)
    if not draw_counts["resolved"]:
        raise ValueError("the draw source bridge did not resolve any writer")
    creation_counts = Counter()
    for row in creations:
        status = "failure" if int(row["hresult"], 16) & 0x80000000 else "success"
        creation_counts[row["kind"], status, source_status(row)] += 1
    if not any(result == "success" and source == "resolved" for _, result, source in creation_counts):
        raise ValueError("expected at least one successful resource creation with an engine source")
    return draw_counts, creation_counts


def main():
    parser = argparse.ArgumentParser(description="Check and summarize DXVK recorder sidecars")
    parser.add_argument("directory", type=Path, nargs="+")
    args = parser.parse_args()
    for directory in args.directory:
        try:
            draws, creations = inspect(directory)
        except (OSError, ValueError) as error:
            parser.error(f"{directory}: {error}")
        print(f"{directory.name}: draws resolved={draws['resolved']} unresolved={draws['unresolved']}")
        for (kind, result, source), count in sorted(creations.items()):
            print(f"{kind}\t{result}\t{source}\t{count}")


if __name__ == "__main__":
    main()
