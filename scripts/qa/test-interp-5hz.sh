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
12 move Player_1 GondorPippin 0 - 2700 1180
10 create Player_1 MoriaSiegeTroll 0 2300,1450,0
10 create PlyrCreeps GondorFarm 0 2300,1700,0
10 create PlyrCreeps GondorFarm 0 2050,1450,0
14 orderattack Player_1 MoriaSiegeTroll 0 PlyrCreeps:GondorFarm:0
16 interp-probe Player_1 GondorPippin 0 12
30 orderattack Player_1 MoriaSiegeTroll 0 PlyrCreeps:GondorFarm:1
31 interp-probe Player_1 MoriaSiegeTroll 0 48
50 quit - - 0
COMMANDS
GENERALSX_TEST_COMMANDS="$out/commands.txt" GENERALSX_TEST_FIXED_CLOCK=0 GENERALSX_TEST_RENDER_SUBSTEPS=4 \
    timeout --signal=INT --kill-after=10 180 "$engine" -headless -noFPSLimit -noaudio -nomusic -novideo -noshellmap \
    -mod "$aotr" -bfme2 "$bfme2" -logicRate 5 -file "$map" > "$out/run.log" 2>&1
grep -Fx 'TEST frame 50: quit' "$out/run.log" > /dev/null

python3 - "$out/run.log" <<'PY'
import math, re, sys

pattern = re.compile(
    r"^TEST interp frame=(\d+) phase=([0-9.]+) id=(\d+) x=(-?[0-9.]+) y=(-?[0-9.]+) z=(-?[0-9.]+) "
    r"prev_x=(-?[0-9.]+) prev_y=(-?[0-9.]+) cur_x=(-?[0-9.]+) cur_y=(-?[0-9.]+) no_previous=(\d)"
    r"(?: turret=(-?[0-9.]+) prev_turret=(-?[0-9.]+) cur_turret=(-?[0-9.]+))?$")
objects = {}
for raw in open(sys.argv[1], errors="replace"):
    line = raw.strip()
    if line.startswith("TEST interp ") and "missing" in line:
        sys.exit(f"FAIL interp_5hz {line}")
    match = pattern.match(line)
    if match:
        objects.setdefault(int(match.group(3)), {}).setdefault(int(match.group(1)), []).append(match.groups())


def full_steps(steps):
    return {frame: rows for frame, rows in steps.items() if [row[1] for row in rows] == ["0.250", "0.500", "0.750", "1.000"]}


def wrap(angle):
    while angle > math.pi:
        angle -= 2 * math.pi
    while angle <= -math.pi:
        angle += 2 * math.pi
    return angle


turreted = [steps for steps in objects.values() if any(row[11] is not None for rows in steps.values() for row in rows)]
walkers = [steps for steps in objects.values() if all(row[11] is None for rows in steps.values() for row in rows)]
if len(walkers) != 1 or len(turreted) != 1:
    sys.exit(f"FAIL interp_5hz expected one walker and one turret probe, got {len(walkers)} and {len(turreted)}")

steps = walkers[0]
if len(steps) != 3 or len(full_steps(steps)) != 3:
    sys.exit(f"FAIL interp_5hz expected 3 full logic steps, got {sorted(steps)}")
moving = 0
for frame, rows in sorted(steps.items()):
    last = rows[-1]
    if (last[3], last[4]) != (last[8], last[9]):
        sys.exit(f"FAIL interp_5hz frame={frame} phase 1 position {last[3]},{last[4]} is not current {last[8]},{last[9]}")
    for axis, prev_index, cur_index in ((3, 6, 8), (4, 7, 9)):
        prev = float(rows[0][prev_index])
        cur = float(rows[0][cur_index])
        values = [float(row[axis]) for row in rows]
        direction = 1 if cur >= prev else -1
        points = [prev] + values
        if any((b - a) * direction < -1e-3 for a, b in zip(points, points[1:])):
            sys.exit(f"FAIL interp_5hz frame={frame} not monotonic from {prev} to {cur}: {values}")
    if float(rows[0][6]) != float(rows[0][8]) or float(rows[0][7]) != float(rows[0][9]):
        moving += 1
if moving != 3:
    sys.exit(f"FAIL interp_5hz object moved in {moving} of 3 steps")

turning = 0
for frame, rows in sorted(full_steps(turreted[0]).items()):
    last = rows[-1]
    if last[11] != last[13]:
        sys.exit(f"FAIL interp_5hz turret frame={frame} phase 1 angle {last[11]} is not current {last[13]}")
    prev = float(rows[0][12])
    total = wrap(float(rows[0][13]) - prev)
    if abs(total) < 1e-4:
        continue
    offsets = [0.0] + [wrap(float(row[11]) - prev) for row in rows]
    direction = 1 if total > 0 else -1
    if any((b - a) * direction < -1e-4 for a, b in zip(offsets, offsets[1:])):
        sys.exit(f"FAIL interp_5hz turret frame={frame} not monotonic: {offsets}")
    turning += 1
if turning == 0:
    sys.exit("FAIL interp_5hz the turret did not turn")
print(f"PASS interp_5hz moving steps=3 turret steps={turning}")
PY
