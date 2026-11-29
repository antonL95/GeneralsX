import re


render_env = {
    "GENERALSX_TRACE_RETAIL_SHADOWS": "1",
    "PLAYTEST_STATIC_CAPTURES": "1",
}


def check(log):
    fits = re.findall(
        r"^\[Retail Shadow\] pass=(\d+) game=(\d+) .* view=740\.000 minTerrain=450\.000"
        r" fit=([\d.]+)x([\d.]+) clipped=(-?\d+) .* target=00000000 clear=00000000 ",
        log,
        re.MULTILINE,
    )
    near = {int(sequence): float(z) for sequence, z in re.findall(
        r"^\[Retail Shadow\] frustum=(\d+) corner=0 world=\([^,]+,[^,]+,([^)]+)\)", log, re.MULTILINE)}
    settled = [(int(sequence), float(width), float(height), int(clipped))
               for sequence, frame, width, height, clipped in fits if int(frame) >= 20]
    if not settled:
        raise RuntimeError("No shadow pass reported the 740 unit view distance and 450 unit floor")
    for sequence, width, height, clipped in settled:
        expected = 4 if near.get(sequence, 0.0) > 450.0 else 0
        if clipped != expected or not 0 < height < width < 740:
            raise RuntimeError(f"Pass {sequence} footprint {width}x{height} clipped={clipped}, "
                               f"expected {expected} clipped rays below a {near.get(sequence)} unit camera")
