import re

SINK_TREE = 1072
DRAIN_FRAME = 210
SINK_FRAMES = 300
SINK_DISTANCE = 9.0
TOLERANCE = 0.1
PUSH_PER_FRAME = 1 / 12
PUSH_TOLERANCE = 0.001


def check_push(log):
    amounts = [float(value) for value in re.findall(r"TEST tree-depletion pushed frame=\d+ found=1 \S+ \S+ amount=([\d.]+)", log)]
    steps = [later - earlier for earlier, later in zip(amounts, amounts[1:])]
    if len(steps) < 5 or any(abs(step - PUSH_PER_FRAME) > PUSH_TOLERANCE for step in steps):
        raise RuntimeError(f"Pushed tree does not advance once per frame: {amounts}")


def check(log):
    check_push(log)
    samples = {
        int(frame): (int(drawn), float(height))
        for frame, drawn, height in re.findall(
            rf"TEST tree-depletion height frame=(\d+) tree={SINK_TREE} drawn=(\d) z=(-?[\d.]+)", log)
    }
    standing = [frame for frame in samples if frame < DRAIN_FRAME]
    sinking = sorted(frame for frame in samples if DRAIN_FRAME < frame < DRAIN_FRAME + SINK_FRAMES)
    after = [frame for frame in samples if frame > DRAIN_FRAME + SINK_FRAMES + 5]
    if not standing or len(sinking) < 5 or not after:
        raise RuntimeError(f"Tree height samples are missing: {samples}")
    start = samples[standing[0]][1]
    for frame in sinking:
        drawn, height = samples[frame]
        expected = start - SINK_DISTANCE * (frame - DRAIN_FRAME) / SINK_FRAMES
        if not drawn or abs(height - expected) > TOLERANCE:
            raise RuntimeError(f"Tree height {height} at frame {frame}, expected {expected:.3f}: {samples}")
    if any(samples[frame][0] for frame in after):
        raise RuntimeError(f"The sunk tree is still drawn: {samples}")
