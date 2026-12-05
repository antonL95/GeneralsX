import re


RESET_FRAME = 80
render_env = {
    "GENERALSX_TEST_RENDER_SIZE": f"{RESET_FRAME}:1280x720",
    "GENERALSX_TRACE_RETAIL_SHADOWS": "1",
}


def check(log):
    resets = re.findall(r"^TEST render-size frame=(\d+) size=(\S+) changed=(\d+)$", log, re.MULTILINE)
    if resets != [(str(RESET_FRAME), "1280x720", "1")]:
        raise RuntimeError(f"Expected one successful same-size device reset at frame {RESET_FRAME}, got {resets}")

    casters = {
        int(frame): (int(trees), int(cutouts), geometry, int(failures))
        for frame, trees, cutouts, geometry, failures in re.findall(
            r"\[Retail Shadow\] pass=\d+ game=(\d+) .* trees=(\d+) cutouts=(\d+) hash=([0-9a-f]+) failures=(\d+)",
            log,
        )
    }
    before = casters.get(RESET_FRAME - 1)
    if before is None or before[0] == 0 or before[1] != before[0] or before[3] != 0:
        raise RuntimeError(f"Expected trees with cutout textures before reset, got {before}")

    for frame in (RESET_FRAME, RESET_FRAME + 1, 90, 160):
        after = casters.get(frame)
        if after != before:
            raise RuntimeError(
                f"Device reset changed tree shadows at frame {frame}. "
                f"Expected {before}, got {after} (trees, cutouts, geometry, failed draws)"
            )
