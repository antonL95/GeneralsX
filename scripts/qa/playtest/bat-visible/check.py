import sys

from PIL import Image


render_env = {"GENERALSX_TEST_DRAWTRACE": "WildGiantBatInterface"}


def check(log):
    for expected in ("WildGiantBatInterface module ModuleTag_01 model wunbat_skn", "WUNBAT_SKN.OBJVAMPIRE_BAT:shown"):
        if expected not in log:
            raise RuntimeError(f"Missing expected draw trace: {expected}")


def changed(first, second, box):
    return sum(
        1
        for y in range(box[1], box[3])
        for x in range(box[0], box[2])
        if sum(abs(a - b) for a, b in zip(first.getpixel((x, y)), second.getpixel((x, y)))) > 90
    )


def check_captures(output, frames):
    if 28 not in frames or 45 not in frames:
        raise RuntimeError("Frames 28 and 45 are required")
    ground = Image.open(output / "frame-0028.png").convert("RGB")
    flight = Image.open(output / "frame-0045.png").convert("RGB")
    checks = (
        ("bat on the ground at frame 28", (615, 300, 680, 355), 200),
        ("bat in flight at frame 45", (610, 200, 665, 270), 200),
        ("still terrain", (900, 500, 965, 555), -1),
    )
    failures = []
    for name, box, minimum in checks:
        count = changed(ground, flight, box)
        print(f"bat-visible {name} {box} changed {count}", file=sys.stderr)
        if minimum < 0 and count > 10:
            failures.append(f"{name}: expected no change in {box}, saw {count}")
        elif minimum >= 0 and count < minimum:
            failures.append(f"{name}: expected at least {minimum} changed pixels in {box}, saw {count}")
    if failures:
        raise RuntimeError("\n".join(failures))
