import re

from PIL import Image


def check(log):
    match = re.search(r"TEST particle-systems frame=260 name=BuildingContructDust systems=(\d+) particles=(\d+)", log)
    if not match or int(match.group(1)) < 1 or int(match.group(2)) < 8:
        raise RuntimeError("BuildingContructDust did not build up a cloud by frame 260")


def check_captures(output, _frames):
    with Image.open(output / "frame-0260.png") as before, Image.open(output / "frame-0300.png") as after:
        before_rgb = before.convert("RGB")
        after_rgb = after.convert("RGB")
        bp = before_rgb.load()
        ap = after_rgb.load()

        x0, x1 = 540, 740
        y0, y1 = 250, 403
        visible_pixels = 0
        sharp_drops = []
        for x in range(x0, x1):
            col = [max(abs(ap[x, y][c] - bp[x, y][c]) for c in range(3)) for y in range(y0, y1 + 3)]
            for idx in range(len(col) - 2):
                d0 = col[idx]
                if d0 >= 12:
                    visible_pixels += 1
                if d0 >= 18 and col[idx + 1] <= 2 and col[idx + 2] <= 2:
                    sharp_drops.append((x, y0 + idx, d0, col[idx + 1]))

        if visible_pixels < 3000:
            raise RuntimeError(f"Expected an active construction cloud, saw only {visible_pixels} changing mist pixels")
        if len(sharp_drops) > 12:
            sample = ", ".join(f"(x={x},y={y}:{d0}->{d1})" for x, y, d0, d1 in sharp_drops[:6])
            raise RuntimeError(f"Sharp cut detected in construction mist ({len(sharp_drops)} cols): {sample}")
