import runpy
import sys
from pathlib import Path
import re

from PIL import Image, ImageStat


render_env = {"GENERALSX_TRACE_RETAIL_SHADOWS": "1"}
check_footprint = runpy.run_path(str(Path(__file__).resolve().parent.parent / "shadow_footprint.py"))["check_footprint"]


def check(log):
    passes = [dict(re.findall(r"(\w+)=(\S+)", line))
              for line in log.splitlines() if line.startswith("[Retail Shadow] pass=")]
    if not passes:
        raise RuntimeError("No retail shadow pass ran")
    if any(entry["target"] != "00000000" or entry["clear"] != "00000000" or entry["failures"] != "0"
           for entry in passes):
        raise RuntimeError("A shadow caster pass failed to render")
    check_footprint(log, [30, 31, 32], [42, 43], (1489.0, 809.0), (754.0, 411.0))
    print(f"Retail shadow passes {len(passes)}", file=sys.stderr)


def luma(image, area):
    red, green, blue = ImageStat.Stat(image.crop(area)).mean
    return 0.299 * red + 0.587 * green + 0.114 * blue


def check_captures(output, frames):
    with Image.open(output / "frame-0030.png") as capture:
        image = capture.convert("RGB")
    shadow = luma(image, (250, 385, 330, 420))
    lit = luma(image, (240, 470, 330, 520))
    ratio = shadow / lit if lit else 0.0
    print(f"Fortress shadow on snow: shadow={shadow:.1f} lit={lit:.1f} ratio={ratio:.3f}", file=sys.stderr)
    if not 0.30 <= ratio <= 0.50:
        raise RuntimeError(f"Fortress shadow to lit snow luma ratio {ratio:.3f} is outside 0.30 to 0.50")
