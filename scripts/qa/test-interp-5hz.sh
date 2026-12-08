#!/bin/sh
set -eu
export LC_ALL=C

build=$(cd "${1:?build directory required}" && pwd)
rotwk=${PKGS1_ROTWK_DATA:-/game-install/rotwk}
aotr=${PKGS1_AOTR_DATA:-/game-install/aotr}
bfme2=${PKGS1_BFME2_DATA:-/game-install/bfme2}
map="$aotr/UserData/Maps/AotR Training Grounds/AotR Training Grounds.map"
engine="$build/GeneralsMD/GeneralsXZH"

out=$(mktemp -d "$build/interp-5hz.XXXXXX")
trap 'rm -rf "$out"' EXIT
export HOME="$out/home" XDG_DATA_HOME="$out/data" XDG_CONFIG_HOME="$out/config" XDG_CACHE_HOME="$out/cache" XDG_RUNTIME_DIR="$out/runtime"
mkdir -p -m 700 "$HOME" "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$XDG_RUNTIME_DIR"
export SDL_AUDIO_DRIVER=dummy
export LD_LIBRARY_PATH=$(find "$build" -path "$build/bench" -prune -o -path "$build/match" -prune -o -name '*.so*' -printf '%h\n' | sort -u | paste -sd :)

cd "$rotwk"

cat > "$out/commands.txt" <<'COMMANDS'
10 create Player_1 GondorPippin 0 2280,1180,0
10 create Player_1 MoriaSiegeTroll 0 2300,1450,0
10 create PlyrCreeps GondorFarm 0 2300,1700,0
10 create PlyrCreeps GondorFarm 0 2050,1450,0
10 create Player_1 MordorGreatBeast 0 2700,1450,0
10 create Player_1 MordorArcherOnBeast 0 2700,1500,0
12 move Player_1 GondorPippin 0 - 2700 1180
12 tc-board Player_1 MordorGreatBeast 0 Player_1:MordorArcherOnBeast:0,beast
14 orderattack Player_1 MoriaSiegeTroll 0 PlyrCreeps:GondorFarm:0
16 interp-probe Player_1 GondorPippin 0 12
20 interp-probe Player_1 CatapultTrollRockProjectile 0 4
21 interp-probe Player_1 MordorArcherOnBeast 0 16
21 interp-probe Player_1 CatapultTrollRockProjectile 0 4
22 tc-eject Player_1 MordorGreatBeast 0 Player_1:MordorArcherOnBeast:0,beast
22 interp-probe Player_1 CatapultTrollRockProjectile 0 4
23 interp-probe Player_1 CatapultTrollRockProjectile 0 4
24 interp-probe Player_1 CatapultTrollRockProjectile 0 4
25 interp-probe Player_1 CatapultTrollRockProjectile 0 4
26 interp-probe Player_1 CatapultTrollRockProjectile 0 4
27 interp-probe Player_1 CatapultTrollRockProjectile 0 4
28 interp-probe Player_1 CatapultTrollRockProjectile 0 4
29 interp-probe Player_1 CatapultTrollRockProjectile 0 4
30 orderattack Player_1 MoriaSiegeTroll 0 PlyrCreeps:GondorFarm:1
30 interp-probe Player_1 CatapultTrollRockProjectile 0 4
31 interp-probe Player_1 MoriaSiegeTroll 0 48
48 move Player_1 GondorPippin 0 - 2280 1180
50 interp-probe Player_1 GondorPippin 0 24
51 logic-pause - - 0 8
70 quit - - 0
COMMANDS
GENERALSX_TEST_COMMANDS="$out/commands.txt" GENERALSX_TEST_FIXED_CLOCK=0 GENERALSX_TEST_RENDER_SUBSTEPS=4 \
    timeout --signal=INT --kill-after=10 180 "$engine" -headless -noFPSLimit -noaudio -nomusic -novideo -noshellmap \
    -mod "$aotr" -bfme2 "$bfme2" -logicRate 5 -file "$map" > "$out/run.log" 2>&1
grep -Fx 'TEST frame 70: quit' "$out/run.log" > /dev/null

python3 - "$out/run.log" <<'PY'
import math, re, sys

pattern = re.compile(
    r"^TEST interp frame=(\d+) phase=([0-9.]+) id=(\d+) x=(-?[0-9.]+) y=(-?[0-9.]+) z=(-?[0-9.]+) "
    r"prev_x=(-?[0-9.]+) prev_y=(-?[0-9.]+) cur_x=(-?[0-9.]+) cur_y=(-?[0-9.]+) no_previous=(\d)"
    r"(?: turret=(-?[0-9.]+) prev_turret=(-?[0-9.]+) cur_turret=(-?[0-9.]+))?$")
created = re.compile(r"^TEST frame \d+: create (\S+) for \S+ id=(\d+) ")
FULL = ["0.250", "0.500", "0.750", "1.000"]
templates = {}
lines = {}
pauses = 0
for raw in open(sys.argv[1], errors="replace"):
    line = raw.strip()
    if line.startswith("TEST interp ") and "missing" in line:
        sys.exit(f"FAIL interp_5hz {line}")
    match = created.match(line)
    if match:
        templates[int(match.group(2))] = match.group(1)
    if line.startswith("TEST logic-resume "):
        pauses += 1
    match = pattern.match(line)
    if match:
        lines.setdefault(int(match.group(3)), []).append(match.groups())


def steps_of(rows):
    steps = {}
    for row in rows:
        steps.setdefault(int(row[0]), []).append(row)
    return steps


def wrap(angle):
    while angle > math.pi:
        angle -= 2 * math.pi
    while angle <= -math.pi:
        angle += 2 * math.pi
    return angle


def distinct_phases(step):
    seen = {}
    for row in step:
        seen.setdefault(row[1], row)
    return list(seen.values())


def moving_steps(name, rows):
    count = 0
    for frame, step in sorted(steps_of(rows).items()):
        step = distinct_phases(step)
        if [row[1] for row in step] != FULL or step[0][10] == "1":
            continue
        last = step[-1]
        if (last[3], last[4]) != (last[8], last[9]):
            sys.exit(f"FAIL interp_5hz {name} frame={frame} phase 1 position {last[3]},{last[4]} is not current {last[8]},{last[9]}")
        moved = False
        for axis, prev_index, cur_index in ((3, 6, 8), (4, 7, 9)):
            prev = float(step[0][prev_index])
            cur = float(step[0][cur_index])
            direction = 1 if cur >= prev else -1
            points = [prev] + [float(row[axis]) for row in step]
            if any((b - a) * direction < -1e-3 for a, b in zip(points, points[1:])):
                sys.exit(f"FAIL interp_5hz {name} frame={frame} not monotonic from {prev} to {cur}: {points}")
            moved = moved or prev != cur
        count += moved
    return count


def by_template(name):
    return [rows for oid, rows in lines.items() if templates.get(oid) == name]


walker = by_template("GondorPippin")
if len(walker) != 1:
    sys.exit("FAIL interp_5hz no walker probe")
moving = moving_steps("moving", walker[0])
if moving < 6:
    sys.exit(f"FAIL interp_5hz walker moved in {moving} full steps, expected at least 6")

held = 0
for frame, step in steps_of(walker[0]).items():
    for previous, row in zip(step, step[1:]):
        if row[1] == previous[1]:
            if row[3:6] != previous[3:6]:
                sys.exit(f"FAIL interp_5hz pause frame={frame} drawn position changed while paused")
            held += 1
if pauses != 1 or held < 7:
    sys.exit(f"FAIL interp_5hz pause resumed={pauses} held frames={held}")

troll = by_template("MoriaSiegeTroll")
turning = 0
for frame, step in sorted(steps_of(troll[0] if troll else []).items()):
    if [row[1] for row in step] != FULL or step[0][11] is None:
        continue
    last = step[-1]
    if last[11] != last[13]:
        sys.exit(f"FAIL interp_5hz turret frame={frame} phase 1 angle {last[11]} is not current {last[13]}")
    prev = float(step[0][12])
    total = wrap(float(step[0][13]) - prev)
    if abs(total) < 1e-4:
        continue
    offsets = [0.0] + [wrap(float(row[11]) - prev) for row in step]
    direction = 1 if total > 0 else -1
    if any((b - a) * direction < -1e-4 for a, b in zip(offsets, offsets[1:])):
        sys.exit(f"FAIL interp_5hz turret frame={frame} not monotonic: {offsets}")
    turning += 1
if turning == 0:
    sys.exit("FAIL interp_5hz the turret did not turn")

projectile = 0
for oid, rows in lines.items():
    if oid not in templates:
        unique = list({row: None for row in rows})
        projectile += moving_steps(f"projectile {oid}", unique)
if projectile == 0:
    sys.exit("FAIL interp_5hz no projectile step moved")

rider = by_template("MordorArcherOnBeast")
if not rider:
    sys.exit("FAIL interp_5hz no rider probe")
snaps = [step for frame, step in sorted(steps_of(rider[0]).items()) if step[0][10] == "1"]
if not snaps:
    sys.exit("FAIL interp_5hz the unloaded rider never showed no_previous=1")
exit_step = snaps[-1]
if any((row[3], row[4]) != (row[8], row[9]) for row in exit_step):
    sys.exit(f"FAIL interp_5hz unload drew a point between carrier and exit: {[(row[3], row[4]) for row in exit_step]}")

print(f"PASS interp_5hz moving={moving} turret={turning} projectile={projectile} unload=snap pause={held}")
PY
