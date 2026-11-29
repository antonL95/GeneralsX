import re


def check(log):
    parked = {phase: int(count) for phase, count in re.findall(r"AUDIO CULL (\S+) parked=(\d+)", log)}
    entries = parked.get("far", 0)
    if entries < 1:
        raise RuntimeError(f"Out of range entry was not parked: {parked}")
    expected = {"far": entries, "moved60": entries, "moved62": 0, "above": entries, "near": 0, "hidden": entries, "frames": entries}
    if parked != expected:
        raise RuntimeError(f"Parked entries {parked} expected {expected}")
