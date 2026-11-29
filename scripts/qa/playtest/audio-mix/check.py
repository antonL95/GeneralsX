import re

GAIN = re.compile(r"AUDIO GAIN event=(AudioMix\w+) slider=(\w+) ducking=([\d.]+) zoom=([\d.]+) offscreen=([\d.]+) gain=([\d.]+)")


def check(log):
    rounds = []
    for line in log.splitlines():
        match = GAIN.search(line)
        if match:
            if not rounds or match[1] in rounds[-1]:
                rounds.append({})
            rounds[-1][match[1]] = (match[2], float(match[3]), float(match[6]))
    if len(rounds) != 2:
        raise RuntimeError(f"Expected two gain dumps: {rounds}")
    before, after = rounds
    sliders = {name: value[0] for name, value in after.items()}
    if sliders != {
        "AudioMixEffect": "SOUNDFX", "AudioMixAmbient": "AMBIENT", "AudioMixMusic": "MUSIC",
        "AudioMixDialog": "VOICE", "AudioMixMovie": "MOVIE", "AudioMixDucker": "NONE",
    }:
        raise RuntimeError(f"Wrong submix routing: {sliders}")
    if set(before) != {"AudioMixEffect", "AudioMixAmbient", "AudioMixMusic", "AudioMixDialog", "AudioMixMovie"} or any(value[1] != 1.0 for value in before.values()):
        raise RuntimeError(f"Unexpected state before the ducker started: {before}")
    for name, ducking in {"AudioMixEffect": 0.5, "AudioMixAmbient": 0.8, "AudioMixMusic": 0.4, "AudioMixDialog": 0.6, "AudioMixMovie": 1.0}.items():
        if abs(after[name][1] - ducking) > 0.001 or abs(after[name][2] - before[name][2] * ducking) > 0.002:
            raise RuntimeError(f"{name} did not duck to {ducking}: before {before[name]}, after {after[name]}")
    if after["AudioMixDucker"][1] != 1.0 or after["AudioMixDucker"][2] != 1.0:
        raise RuntimeError(f"An event with its own multipliers must not duck itself: {after['AudioMixDucker']}")
