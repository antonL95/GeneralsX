import re

engine_args = ["-logicRate", "5"]

render_env = {"GENERALSX_TEST_RENDER_SUBSTEPS": "4"}


def check(log):
    steps = {}
    for frame, phase, x in re.findall(r"TEST camera-lock frame=(\d+) phase=([0-9.]+) x=(-?[0-9.]+) y=-?[0-9.]+", log):
        steps.setdefault(int(frame), []).append((phase, float(x)))
    smooth = 0
    for frame, rows in sorted(steps.items()):
        if [phase for phase, _ in rows] != ["0.250", "0.500", "0.750", "1.000"]:
            continue
        xs = [x for _, x in rows]
        if any(b < a for a, b in zip(xs, xs[1:])):
            raise RuntimeError(f"Camera moved backwards at logic frame {frame}: {xs}")
        if all(b > a for a, b in zip(xs, xs[1:])):
            smooth += 1
    if smooth < 3:
        raise RuntimeError(f"Camera moved on every render frame of only {smooth} logic steps: {sorted(steps.items())[:6]}")
    print(f"camera follow smooth steps={smooth}")
