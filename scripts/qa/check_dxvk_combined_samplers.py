import argparse
import csv
import json
import re
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description="Require issued Vulkan sampler and view metadata for terrain draws")
    parser.add_argument("reference", type=Path)
    args = parser.parse_args()
    with (args.reference / "drawlist.tsv").open(encoding="utf-8", newline="") as stream:
        draws = {
            (int(row["frame"]), int(row["seq"])): row
            for row in csv.DictReader(stream, delimiter="\t")
            if row["label"] in ("terrain-retail", "terrain-shroud")
        }
    checked = set()
    failures = 0
    with (args.reference / "dxvk-state.jsonl").open(encoding="utf-8") as stream:
        for line in stream:
            row = json.loads(line)
            key = row["frame"], row["sequence"]
            draw = draws.get(key)
            if not draw:
                continue
            state = row["state"]
            owner = draw["label"] if draw["label"] == "terrain-shroud" else "terrain-blend"
            if owner == "terrain-blend" and not state["blend"]["enabled"]:
                continue
            slots = {int(slot) for slot in re.findall(r"(?:^|,)(\d+)=", draw["textures"])}
            for binding in state["resources"]:
                slot = binding["slot"] - 13
                if binding["stage"] != 16 or binding["type"] != 1 or slot not in slots:
                    continue
                checked.add(owner)
                for field in ("format", "sampler"):
                    if field not in binding:
                        print(f"FAIL\t{key[0]}\t{owner}\t{key[1]}\ttexture.pixel_{slot}.{field}\t<present>\t<missing>")
                        failures += 1
    for owner in sorted({"terrain-shroud", "terrain-blend"} - checked):
        print(f"FAIL\t-\t{owner}\t-\tcombinedSampler\t<present>\t<missing>")
        failures += 1
    if not failures:
        print("EQUAL combined image sampler metadata present for shroud and terrain blend")
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
