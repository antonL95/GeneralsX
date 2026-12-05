import re


render_env = {"GENERALSX_TEST_DYNDECAL": "1"}
ENTRY = 40
EXIT = 265
RISE_FRAMES = 210
FALL_FRAMES = 6
PEAK_OPACITY = 255
TEXTURE = "exfrodostingglow"


def check(log):
    conditions = {
        int(frame): int(state)
        for frame, state in re.findall(
            r"^TEST lua bulk condition frame=(\d+) player=Player_1 set=([01])$",
            log,
            re.MULTILINE,
        )
    }
    if conditions != {39: 0, 42: 1, 264: 1, 267: 0}:
        raise RuntimeError(f"Expected the model condition to switch on and off, got {conditions}")

    events = set()
    for frame, object_id, texture, kind, opacity, phase in re.findall(
        r"^TEST dyndecal frame=(\d+) object=(\d+) texture=(\S+)"
        r" type=(\w+) opacity=(\d+) phase=(\w+)$",
        log,
        re.MULTILINE,
    ):
        if texture.lower().removesuffix(".tga") == TEXTURE:
            events.add((int(frame), object_id, kind, int(opacity), phase))
    if not events:
        raise RuntimeError("The dynamic model condition was active but emitted no additive ground decal")
    if len({event[1] for event in events}) != 1 or {event[2] for event in events} != {"additive"}:
        raise RuntimeError("Expected one additive dynamic decal on the scene actor")

    active = {frame: opacity for frame, _, _, opacity, phase in events if phase == "active"}
    fading = {frame: opacity for frame, _, _, opacity, phase in events if phase == "fading"}
    released = {(frame, opacity) for frame, _, _, opacity, phase in events if phase == "released"}
    if not active or not fading or len(active) + len(fading) + len(released) != len(events):
        raise RuntimeError("Expected one opacity per frame through the active, fading and release phases")

    first, leave = min(active), min(fading)
    if first not in (ENTRY, ENTRY + 1) or leave not in (EXIT, EXIT + 1):
        raise RuntimeError(f"Unexpected decal state transitions at frames {first} and {leave}")
    expected_active = {
        frame: min(PEAK_OPACITY, (PEAK_OPACITY * (frame - first) + RISE_FRAMES - 1) // RISE_FRAMES)
        for frame in range(first, leave)
    }
    if active != expected_active:
        wrong_frames = sorted(frame for frame in active.keys() | expected_active.keys()
                              if active.get(frame) != expected_active.get(frame))
        frame = wrong_frames[0]
        raise RuntimeError(f"Fade in or hold differs at frame {frame}. Got {active.get(frame)}, "
                           f"expected {expected_active.get(frame)}")
    expected_fading = {
        frame: (PEAK_OPACITY * (leave + FALL_FRAMES - frame) + FALL_FRAMES - 1) // FALL_FRAMES
        for frame in range(leave, leave + FALL_FRAMES)
    }
    if fading != expected_fading or released != {(leave + FALL_FRAMES, 0)}:
        raise RuntimeError(f"Expected fade {expected_fading} and release at frame {leave + FALL_FRAMES}. "
                           f"Got fade {fading} and release {released}")
