import re


render_env = {
    "GENERALSX_TEST_STANDING_WAVE_DRAW": "1",
    "PLAYTEST_STATIC_CAPTURES": "1",
}


def check(log):
    load = re.search(r"^TEST map-standing-wave-load areas=(\d+) segments=(\d+) waves=(\d+)$", log, re.MULTILINE)
    if not load:
        raise RuntimeError("The Andrast standing waves were not loaded")
    areas, segments, waves = (int(value) for value in load.groups())
    if areas != 5 or segments <= 0 or waves != segments:
        raise RuntimeError(f"Expected one wave per authored segment on five areas, got {load.group(0)}")
    tracks = re.findall(
        r"^TEST map-standing-wave-track area=(\d+) from=(\S+),(\S+) to=(\S+),(\S+) mid=(\S+),(\S+) offset=(-?\d+) total=(\d+) level=\S+ additive=\d texture=\S+$",
        log, re.MULTILINE)
    if len(tracks) != waves:
        raise RuntimeError(f"Expected {waves} track lines, got {len(tracks)}")
    totals = {}
    for track in tracks:
        x0, y0, x1, y1, mx, my = (float(value) for value in track[1:7])
        if abs((x0 + x1) / 2 - mx) > 0.02 or abs((y0 + y1) / 2 - my) > 0.02:
            raise RuntimeError(f"Wave not centred on its authored segment: {track}")
        if int(track[8]) <= 0:
            raise RuntimeError(f"Wave has no cycle: {track}")
        totals[(track[5], track[6])] = int(track[8])
    draws = re.findall(r"^TEST map-standing-wave-draw frame=(\d+) quads=(\d+) phase=(-?\d+) at=(\S+),(\S+)$", log, re.MULTILINE)
    visible = [draw for draw in draws if int(draw[1]) > 0]
    if not visible:
        raise RuntimeError("The Andrast shoreline submitted no authored wave quads")
    advanced = 0
    for previous, current in zip(visible, visible[1:]):
        if (previous[3], previous[4]) != (current[3], current[4]):
            continue
        total = totals.get((current[3], current[4]))
        if total is None:
            raise RuntimeError(f"Drawn wave at {current[3]},{current[4]} has no track line")
        frames = int(current[0]) - int(previous[0])
        expected = (int(previous[2]) + frames * 1000 // 30) % total
        if frames > 0 and abs(int(current[2]) - expected) > 1 and abs(int(current[2]) - expected) < total - 1:
            raise RuntimeError(f"Wave phase did not advance with time: {previous} then {current}, expected {expected}")
        if frames > 0:
            advanced += 1
    if advanced == 0:
        raise RuntimeError("No consecutive draws of the same wave to check the phase")


def check_captures(output, frames):
    from PIL import Image

    box = (1100, 250, 1280, 450)
    for frame in frames:
        crop = Image.open(output / f"frame-{frame:04d}.png").convert("L").crop(box)
        bright = sum(1 for value in crop.get_flattened_data() if value > 50)
        if bright < 5:
            raise RuntimeError(f"Frame {frame}: expected a white wave crest in {box}, saw {bright} pixels above luma 50")
