import re


render_env = {"GENERALSX_TEST_LIGHTNING": "1", "PLAYTEST_STATIC_CAPTURES": "1"}
HIGHEST_GROUND = 62.0


def check(log):
    heights = [float(z) for z in re.findall(
        r"TEST particle-endpoints id=\d+ LightningStrike[23]? source=\S+ target=[\d.-]+,[\d.-]+,([\d.-]+)", log)]
    if len(heights) != 6:
        raise RuntimeError(f"Expected 6 aimed beams, got {len(heights)}")
    if min(heights) < HIGHEST_GROUND + 3:
        raise RuntimeError(f"A beam ended at the ground instead of the pelvis bone: {heights}")
