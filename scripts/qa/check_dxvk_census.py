import argparse
import csv
import re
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


def source_site(row, symbols):
    if source_status(row) == "resolved":
        return row["file"], int(row["line"])
    symbol = symbols.get((row.get("image_base"), row.get("return_address")), "")
    match = re.search(r"\(([^()\t]+):(\d+)\)$", symbol)
    if match and int(match[2]) > 0:
        return match[1], int(match[2])
    return "-", 0


def load_symbols(directory):
    rows = read_rows(directory / "return-symbols.tsv", ("image_base", "return_address", "symbol"))
    return {(row["image_base"], row["return_address"]): row["symbol"] for row in rows}


def inspect(directory, require_return_sites=False, resolve_return_sites=False):
    draw_keys = ("frame", "seq", "label")
    return_keys = ("image_base", "return_address") if require_return_sites else ()
    draws = read_rows(directory / "drawlist.tsv", draw_keys)
    sources = read_rows(directory / "draw-sources.tsv", (*draw_keys, "file", "line", *return_keys))
    if [tuple(row[key] for key in draw_keys) for row in draws] != [
        tuple(row[key] for key in draw_keys) for row in sources
    ]:
        raise ValueError("the source rows do not match the legacy draws in order")
    creations = read_rows(directory / "creations.tsv",
                          ("frame", "label", "file", "line", "kind", "width", "height",
                           "depth", "levels", "bytes", "format", "hresult", *return_keys))
    if not sources or not creations:
        raise ValueError("expected draw source and resource creation events")
    if not any(int(row["frame"]) == 0 for row in creations):
        raise ValueError("resource census missed startup")
    if resolve_return_sites:
        symbols = load_symbols(directory)
    else:
        symbols = {}
    sample_frames = None
    coverage = directory / "coverage.tsv"
    if coverage.is_file():
        sample_frames = {
            frame
            for row in read_rows(coverage, ("first_sample", "last_sample"))
            for frame in range(int(row["first_sample"]), int(row["last_sample"]) + 1)
        }
    draw_sites = Counter(
        (row["label"], *source_site(row, symbols))
        for row in sources if sample_frames is None or int(row["frame"]) in sample_frames
    )
    draw_counts = Counter()
    for (_, path, _), count in draw_sites.items():
        draw_counts["unresolved" if path == "-" else "resolved"] += count
    if not draw_counts["resolved"]:
        raise ValueError("the draw source bridge did not resolve any writer")
    if require_return_sites and not any(
        row["label"] == "world" and source_status(row) == "unresolved"
        and int(row["return_address"], 16) > int(row["image_base"], 16) > 0
        for row in sources
    ):
        raise ValueError("expected an engine return address for an unscoped world draw")
    creation_counts = Counter()
    for row in creations:
        status = "failure" if int(row["hresult"], 16) & 0x80000000 else "success"
        path, _ = source_site(row, symbols)
        creation_counts[row["kind"], status, "unresolved" if path == "-" else "resolved"] += 1
    if not any(result == "success" and source == "resolved" for _, result, source in creation_counts):
        raise ValueError("expected at least one successful resource creation with an engine source")
    return draw_counts, creation_counts, draw_sites


def main():
    parser = argparse.ArgumentParser(description="Check and summarize DXVK recorder sidecars")
    parser.add_argument("directory", type=Path, nargs="+")
    parser.add_argument("--require-return-sites", action="store_true")
    parser.add_argument("--resolve-return-sites", action="store_true")
    parser.add_argument("--show-world-sites", action="store_true")
    args = parser.parse_args()
    for directory in args.directory:
        try:
            draws, creations, sites = inspect(directory, args.require_return_sites, args.resolve_return_sites)
        except (OSError, ValueError) as error:
            parser.error(f"{directory}: {error}")
        print(f"{directory.name}: draws resolved={draws['resolved']} unresolved={draws['unresolved']}")
        for (kind, result, source), count in sorted(creations.items()):
            print(f"{kind}\t{result}\t{source}\t{count}")
        if args.show_world_sites:
            for (label, path, line), count in sites.most_common():
                if label == "world":
                    print(f"{label}\t{path}\t{line}\t{count}")


if __name__ == "__main__":
    main()
