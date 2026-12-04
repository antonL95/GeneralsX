import re
import sys
from pathlib import Path


def check(log):
    states = re.findall(r"BUILD REPLACE frame=(\d+) money=(\d+) old=(\d+) new=(\d+)", log)
    expected = [("22", "0", "1", "0"), ("25", "0", "0", "1")]
    if states != expected:
        raise RuntimeError(f"Construction state {states}, expected {expected}")
    events = re.findall(r"AUDIO TRACE frame=(\d+) kind=sound-queue owner=\d+ handle=\d+ event=PlaceBuilding\b", log)
    if events != ["21", "23"]:
        raise RuntimeError(f"Placement sound frames {events}, expected 21 and 23")
    print(f"Construction state {states}, placement sound frames {events}")


if __name__ == "__main__":
    check(Path(sys.argv[1]).read_text(errors="replace"))
