render_env = {"GENERALSX_TRACE_RETAIL_PARTICLE_SPAWNS": "1", "PLAYTEST_STATIC_CAPTURES": "1"}


def check(log):
    if "name=FireBuildingLarge" not in log:
        raise RuntimeError("No damage state particle system was created")
