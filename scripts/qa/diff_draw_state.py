import argparse
import json
import sys
from collections import defaultdict
from pathlib import Path


MISSING = "<missing>"
PRESENT = "<present>"


def flatten(state, prefix=""):
    for key, value in state.items():
        if not key or any(c in key for c in ".\t\n\r"):
            raise ValueError(f"invalid state field {key!r}")
        field = f"{prefix}.{key}" if prefix else key
        if isinstance(value, dict) and value:
            yield from flatten(value, field)
        else:
            yield field, json.dumps(value, separators=(",", ":"), sort_keys=True, allow_nan=False)


def read_capture(path):
    rows = defaultdict(list)
    with path.open(encoding="utf-8") as stream:
        for line_number, line in enumerate(stream, 1):
            try:
                row = json.loads(line)
                frame, owner, draw = row["frame"], row["owner"], row["draw"]
                if type(frame) is not int or frame < 0:
                    raise ValueError("frame must be a nonnegative integer")
                if any(not isinstance(value, str) or not value or any(c in value for c in "\t\n\r")
                       for value in (owner, draw)):
                    raise ValueError("owner and draw must be nonempty strings without tabs or newlines")
                state = row["state"]
                if not isinstance(state, dict) or not state:
                    raise ValueError("state must be a nonempty object")
                rows[frame, owner, draw].append(dict(flatten(state)))
            except (TypeError, KeyError, ValueError) as error:
                raise ValueError(f"{path}:{line_number}: {error}") from error
    return rows


def describe(rows):
    if not rows:
        return MISSING
    return PRESENT if len(rows) == 1 else f"<ambiguous:{len(rows)}>"


def compare(reference, candidate):
    if not reference and not candidate:
        yield (0, "<capture>", "-", "capture", "<draw records>", "<empty>")
    for key in sorted(reference.keys() | candidate.keys()):
        before, after = reference.get(key, []), candidate.get(key, [])
        if len(before) != 1 or len(after) != 1:
            yield (*key, "draw", describe(before), describe(after))
            continue
        expected, actual = before[0], after[0]
        for field in sorted(expected.keys() | actual.keys()):
            old, new = expected.get(field, MISSING), actual.get(field, MISSING)
            if old != new:
                yield (*key, field, old, new)


def main():
    parser = argparse.ArgumentParser(description="Compare normalized per-draw render state JSONL")
    parser.add_argument("reference", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    try:
        reference, candidate = read_capture(args.reference), read_capture(args.candidate)
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        return 2
    failed = False
    for difference in compare(reference, candidate):
        print("FAIL", *difference, sep="\t")
        failed = True
    if failed:
        return 1
    print(f"EQUAL draws={len(reference)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
