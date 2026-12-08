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
16 interp-probe Player_1 GondorPippin 0 12
30 quit - - 0
COMMANDS
GENERALSX_TEST_COMMANDS="$out/commands.txt" GENERALSX_TEST_FIXED_CLOCK=0 GENERALSX_TEST_RENDER_SUBSTEPS=4 \
    timeout --signal=INT --kill-after=10 180 "$engine" -headless -noFPSLimit -noaudio -nomusic -novideo -noshellmap \
    -mod "$aotr" -bfme2 "$bfme2" -logicRate 5 -file "$map" > "$out/run.log" 2>&1
grep -Fx 'TEST frame 30: quit' "$out/run.log" > /dev/null

python3 - "$out/run.log" <<'PY'
import re, sys

pattern = re.compile(
    r"^TEST interp frame=(\d+) phase=([0-9.]+) id=(\d+) x=(-?[0-9.]+) y=(-?[0-9.]+) z=(-?[0-9.]+) "
    r"prev_x=(-?[0-9.]+) prev_y=(-?[0-9.]+) cur_x=(-?[0-9.]+) cur_y=(-?[0-9.]+) no_previous=(\d)$")
steps = {}
for raw in open(sys.argv[1], errors="replace"):
    line = raw.strip()
    if line.startswith("TEST interp ") and "missing" in line:
        sys.exit(f"FAIL interp_5hz {line}")
    match = pattern.match(line)
    if match:
        steps.setdefault(int(match.group(1)), []).append(match.groups())
if len(steps) != 3:
    sys.exit(f"FAIL interp_5hz expected 3 logic steps, got {sorted(steps)}")
moving = 0
for frame, rows in sorted(steps.items()):
    phases = [row[1] for row in rows]
    if phases != ["0.250", "0.500", "0.750", "1.000"]:
        sys.exit(f"FAIL interp_5hz frame={frame} phases={phases}")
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
print("PASS interp_5hz moving steps=3")
PY
