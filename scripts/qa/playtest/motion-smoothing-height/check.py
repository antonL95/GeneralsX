import re
import sys

render_env = {"GENERALSX_TRACE_SMOOTHING": "1"}

WALKER = "GondorAragorn"
FLOATING = "RohanOathbreaker1"
BIRD = "MordorFellBeast"
EXACT = 0.01
SLOPE = 0.05


def point(text):
    return tuple(map(float, text.split(",")))


def distance(a, b):
    return sum((x - y) ** 2 for x, y in zip(a, b)) ** 0.5


def samples(log):
    found = {}
    for match in re.finditer(
            r"TRACE smoothing frame=(\d+) object=\d+ template=(\S+) kind=(\S+) previous=(\S+) current=(\S+) "
            r"next=(\S+) sourced=(\d) source=(\S+)", log):
        frame, template, kind, previous, current, following, sourced, source = match.groups()
        found.setdefault(template, {})[int(frame)] = (
            kind, point(previous), point(current), point(following), int(sourced), float(source))
    return found


def check(log):
    found = samples(log)
    for template, kind in ((WALKER, "walker"), (FLOATING, "floating"), (BIRD, "bird")):
        kinds = {sample[0] for sample in found.get(template, {}).values()}
        if kind not in kinds:
            raise RuntimeError(f"No {kind} samples for {template}: {kinds} {sorted(found)}")

    walker = found[WALKER]
    slope = [frame for frame, (_, previous, current, _, _, _) in walker.items()
             if abs(current[2] - previous[2]) > SLOPE]
    if len(slope) < 3:
        raise RuntimeError(f"The walker was on a slope for only {len(slope)} frames")
    for frame in slope:
        _, previous, current, following, _, _ = walker[frame]
        expected = current[2] + current[2] - previous[2]
        if abs(following[2] - expected) > EXACT:
            raise RuntimeError(f"Walker fourth point {following[2]} at frame {frame}, expected {expected}")
    ahead = [frame for frame in slope if frame + 1 in walker]
    predicted = sum(abs(walker[f][3][2] - walker[f + 1][2][2]) for f in ahead) / len(ahead)
    flat = sum(abs(walker[f][2][2] - walker[f + 1][2][2]) for f in ahead) / len(ahead)
    print(f"smoothing walker frames={len(slope)} height error to next frame={predicted:.4f} flat={flat:.4f}",
          file=sys.stderr)
    if predicted >= flat:
        raise RuntimeError(f"Walker fourth point is no closer to the next height ({predicted}) than flat ({flat})")

    floating = {frame: sample for frame, sample in found[FLOATING].items() if sample[4]}
    if len(floating) < 3:
        for frame, sample in sorted(found[FLOATING].items())[:60]:
            print("floating", frame, sample[2], sample[3], sample[4], sample[5], file=sys.stderr)
        raise RuntimeError(f"The floating unit had a goal height on only {len(floating)} frames")
    for frame, (_, _, current, following, _, goal) in floating.items():
        if distance(following, (current[0], current[1], goal)) > EXACT:
            raise RuntimeError(f"Floating fourth point {following} at frame {frame}, goal {goal} current {current}")
    gaps = [abs(sample[3][2] - sample[2][2]) for sample in floating.values()]
    print(f"smoothing floating frames={len(floating)} max goal minus current={max(gaps):.4f}", file=sys.stderr)

    bird = found[BIRD]
    flying = [f for f in sorted(bird) if f + 1 in bird and bird[f][0] == "bird"
              and distance(bird[f][2], bird[f + 1][2]) > 1.0 and distance(bird[f][3], bird[f][2]) > EXACT]
    if len(flying) < 3:
        raise RuntimeError(f"The bird followed its flight path on only {len(flying)} frames")
    errors = [distance(bird[f][3], bird[f + 1][2]) for f in flying]
    steps = [distance(bird[f][2], bird[f + 1][2]) for f in flying]
    mean_error = sum(errors) / len(errors)
    mean_step = sum(steps) / len(steps)
    print(f"smoothing bird frames={len(flying)} error to next position={mean_error:.4f} step={mean_step:.4f}",
          file=sys.stderr)
    if mean_error > 0.25 * mean_step:
        raise RuntimeError(f"Bird fourth point misses the next position by {mean_error} of a {mean_step} step")
