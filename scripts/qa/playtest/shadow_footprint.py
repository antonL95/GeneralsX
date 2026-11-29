import re


def check_footprint(log, zoomed_out_frames, zoomed_in_frames, zoomed_out, zoomed_in):
    passes = {int(frame): (float(width), float(height), int(clipped)) for frame, width, height, clipped in re.findall(
        r"^\[Retail Shadow\] pass=\d+ game=(\d+) .* fit=([\d.]+)x([\d.]+) clipped=(-?\d+) ", log, re.MULTILINE)}
    for frames, expected in ((zoomed_out_frames, zoomed_out), (zoomed_in_frames, zoomed_in)):
        for frame in frames:
            if frame not in passes:
                raise RuntimeError(f"No shadow pass at frame {frame}")
            width, height, clipped = passes[frame]
            if clipped != 4 or abs(width - expected[0]) > expected[0] * 0.05 or abs(height - expected[1]) > expected[1] * 0.05:
                raise RuntimeError(f"Shadow footprint at frame {frame} is {width}x{height} clipped={clipped}, expected about {expected}")
    hits = re.findall(r"^\[Retail Shadow\] frustum=(\d+) screen=\d hit=1 .* coord=\(([^,]+),([^,]+),([^)]+)\)", log, re.MULTILINE)
    checked = [hit for hit in hits if int(hit[0]) in zoomed_out_frames + zoomed_in_frames]
    if len(checked) != 4 * len(zoomed_out_frames + zoomed_in_frames):
        raise RuntimeError(f"Expected four screen corner ground hits per checked frame, got {len(checked)}")
    outside = [hit for hit in checked if any(not 0.0 <= float(value) <= 1.0 for value in hit[1:])]
    if outside:
        raise RuntimeError(f"Visible ground outside the shadow map: {outside[:4]}")
