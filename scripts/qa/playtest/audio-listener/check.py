import math
import re

LISTENER = re.compile(
    r"AUDIO LISTENER frame=(\d+) camera=([-\d.]+),([-\d.]+),([-\d.]+) "
    r"lookat=([-\d.]+),([-\d.]+),([-\d.]+) listener=([-\d.]+),([-\d.]+),([-\d.]+)"
)
FRACTION = 0.86
MIN_DISTANCE = 100.0
MAX_DISTANCE = 300.0
PULL = 0.6


def expected_listener(camera, look_at):
    offset = [c - l for c, l in zip(camera, look_at)]
    distance = math.sqrt(sum(v * v for v in offset))
    preferred = FRACTION * distance
    if preferred >= MAX_DISTANCE:
        scale, rule = MAX_DISTANCE / distance, "max"
    elif distance <= MIN_DISTANCE:
        scale, rule = 1.0, "ground"
    elif preferred <= MIN_DISTANCE:
        scale, rule = MIN_DISTANCE / distance, "min"
    else:
        scale, rule = FRACTION, "fraction"
    mic = [c - v * scale for c, v in zip(camera, offset)]
    mic[0] += (look_at[0] - mic[0]) * PULL
    mic[1] += (look_at[1] - mic[1]) * PULL
    return mic, rule


def check(log):
    rows = LISTENER.findall(log)
    if [row[0] for row in rows] != ["30", "55"]:
        raise RuntimeError(f"Expected listener traces at frames 30 and 55, saw {[row[0] for row in rows]}")
    rules = []
    heights = []
    for row in rows:
        values = [float(v) for v in row[1:]]
        camera, look_at, listener = values[0:3], values[3:6], values[6:9]
        mic, rule = expected_listener(camera, look_at)
        if any(abs(a - b) > 1.0 for a, b in zip(mic, listener)):
            raise RuntimeError(f"Frame {row[0]} listener {listener} expected {mic} ({rule})")
        rules.append(rule)
        heights.append(camera[2] - look_at[2])
    if not heights[0] < heights[1]:
        raise RuntimeError(f"Camera did not rise between the two traces: {heights}")
    if rules[0] == rules[1]:
        raise RuntimeError(f"Both camera heights used the same placement rule: {rules}")
