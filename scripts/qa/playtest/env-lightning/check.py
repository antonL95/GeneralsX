import math
import re


render_env = {
    "PLAYTEST_FACTION": "FactionArnor",
    "GENERALSX_TEST_WEATHER_DRAW": "1",
    "GENERALSX_TRACE_RETAIL_SHADOWS": "1",
    "PLAYTEST_STATIC_CAPTURES": "1",
}

AUTHORED_POSITIONS = [(25.0, 100.0), (27.0, 113.0), (25.0, 126.0)]
PULSE_SHADOW_COLOR = "ff7f7f7f"


def lightning_ray(tilt, heading):
    a = math.radians(tilt) + math.pi / 2
    b = math.radians(heading)
    return (math.sin(a) * math.cos(b), math.sin(a) * math.sin(b), math.cos(a))


def near_any(ray, rays):
    return any(all(abs(p - q) < 0.002 for p, q in zip(ray, expected)) for expected in rays)


def check(log):
    starts = re.findall(r"^TEST weather-lightning frame=(\d+) duration=10 intensity=0\.250$", log, re.MULTILINE)
    effects = re.findall(r"^\[Retail FXList\] Sound ThunderStrikesStereo owner=\d+ action=start frame=(\d+)$", log, re.MULTILINE)
    if not effects:
        raise RuntimeError("The authored lightning FX never played")
    if starts != effects:
        raise RuntimeError(f"Expected one authored effect at each lightning start, got {starts=} {effects=}")
    if len(starts) < 2:
        raise RuntimeError(f"Expected two lightning pulses, got {starts=}")

    rays = [lightning_ray(*position) for position in AUTHORED_POSITIONS]
    pulse_frames = set()
    for start in map(int, starts):
        pulse_frames.update(range(start, start + 10))

    lights = re.findall(
        r"^TEST weather-lightning-light frame=(\d+) active=(\d) intensity=([0-9.]+) shadow=(\d) color=([0-9A-F]{8}) "
        r"ray=(-?[0-9.]+),(-?[0-9.]+),(-?[0-9.]+)$", log, re.MULTILINE)
    if not lights:
        raise RuntimeError("No lightning light trace")
    for frame, active, intensity, shadow, color, *ray in lights:
        frame = int(frame)
        if active == "1":
            if frame not in pulse_frames or intensity != "0.250" or shadow != "1" or color.lower() != PULSE_SHADOW_COLOR:
                raise RuntimeError(f"Unexpected pulse light state at frame {frame}: {intensity=} {shadow=} {color=}")
            if not near_any(tuple(map(float, ray)), rays):
                raise RuntimeError(f"Pulse shadow ray at frame {frame} is not an authored light position: {ray}")
        elif shadow != "0" or color != "00000000" or float(intensity) != 0.0:
            raise RuntimeError(f"Lightning light not restored at frame {frame}: {intensity=} {shadow=} {color=}")
    ends = [int(frame) for frame, active, *_ in lights if active == "0"]
    if not ends:
        raise RuntimeError("No pulse ended inside the run")

    passes = re.findall(r"^\[Retail Shadow\] light game=(\d+) lightning=(\d) ray=\((-?[0-9.]+),(-?[0-9.]+),(-?[0-9.]+)\) color=([0-9a-f]{8})$",
                        log, re.MULTILINE)
    lit = [entry for entry in passes if entry[1] == "1"]
    calm = [entry for entry in passes if entry[1] == "0"]
    if not lit or not calm:
        raise RuntimeError(f"Expected shadow passes during and outside a pulse, got {len(lit)} and {len(calm)}")
    sun = {tuple(entry[2:5]) for entry in calm}
    calm_colors = {entry[5] for entry in calm}
    if len(sun) != 1 or PULSE_SHADOW_COLOR in calm_colors or len(calm_colors) != 1:
        raise RuntimeError(f"Shadow light outside pulses should stay on the map sun and colour, got {sun=} {calm_colors=}")
    for game, _, x, y, z, color in lit:
        if color != PULSE_SHADOW_COLOR or not near_any((float(x), float(y), float(z)), rays):
            raise RuntimeError(f"Shadow pass at frame {game} did not use the lightning light: ray={(x, y, z)} {color=}")
    after = [entry for entry in calm if int(entry[0]) > min(ends)]
    if not after:
        raise RuntimeError("No shadow pass after a pulse ended")

    scene = re.findall(r"^TEST weather-lightning-scene frame=(\d+) diffuse=([0-9.]+) ambient=([0-9.]+)$", log, re.MULTILINE)
    if not scene:
        raise RuntimeError("The pulse never reached the scene's first global light")
    for frame, diffuse, ambient in scene:
        if int(frame) not in pulse_frames or diffuse != "0.250" or ambient != "0.125":
            raise RuntimeError(f"Scene light pulse at frame {frame}: {diffuse=} {ambient=}, expected 0.250 and 0.125 inside a pulse")
