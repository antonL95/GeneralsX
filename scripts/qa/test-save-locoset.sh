#!/bin/sh
set -eu
export LC_ALL=C

build=$(cd "${1:?build directory required}" && pwd)
rotwk=${PKGS1_ROTWK_DATA:-/game-install/rotwk}
aotr=${PKGS1_AOTR_DATA:-/game-install/aotr}
bfme2=${PKGS1_BFME2_DATA:-/game-install/bfme2}
map="$aotr/maps/map mp druwaith iaur/map mp druwaith iaur.map"
engine=${SAVE_LOCOSET_ENGINE:-"$build/GeneralsMD/GeneralsXZH"}

out=$(mktemp -d "$build/save-locoset.XXXXXX")
trap 'rm -rf "$out"' EXIT
export HOME="$out/home" XDG_DATA_HOME="$out/data" XDG_CONFIG_HOME="$out/config" XDG_CACHE_HOME="$out/cache" XDG_RUNTIME_DIR="$out/runtime"
mkdir -p -m 700 "$HOME" "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$XDG_RUNTIME_DIR"
export SDL_AUDIO_DRIVER=dummy
export LD_LIBRARY_PATH=$(find "$build" -path "$build/bench" -prune -o -path "$build/match" -prune -o -name '*.so*' -printf '%h\n' | sort -u | paste -sd :)

run_engine() {
    log=$1
    cmd=$2
    crc=$3
    shift 3
    export GENERALSX_TEST_COMMANDS="$cmd"
    timeout --signal=INT --kill-after=10 120 "$engine" -headless -noFPSLimit -noaudio -nomusic -novideo -noshellmap \
        -mod "$aotr" -bfme2 "$bfme2" -stepCRCLog "$crc" "$@" > "$log" 2>&1
}

cd "$rotwk"

sav="save-locoset.sav"
cat > "$out/cont.txt" <<EOF
2 create Player_1 LorienSilverTreeSentinelHorde_WotR 0 1200,1200
2 create Player_1 RohanRohirrimHorde 0 1600,1200
3 objupgrade Player_1 RohanRohirrimHorde 0 Upgrade_RohanBasicTraining
6 snapshot-save - - 0 $sav
10 log Player_1 ElvenBanner 0
10 log Player_1 RohanRohirrimBanner 0
20 quit - - 0
EOF

cat > "$out/load.txt" <<EOF
10 log Player_1 ElvenBanner 0
10 log Player_1 RohanRohirrimBanner 0
20 quit - - 0
EOF

run_engine "$out/cont.log" "$out/cont.txt" "$out/cont.crc" -file "$map"
run_engine "$out/load.log" "$out/load.txt" "$out/load.crc" -loadSave "$sav"

grep -Fx 'TEST snapshot-save frame=6 code=0' "$out/cont.log" > /dev/null
grep -Fx 'TEST frame 20: quit' "$out/cont.log" > /dev/null
grep -Fx 'TEST frame 20: quit' "$out/load.log" > /dev/null

python3 - "$out/cont.crc" "$out/load.crc" "$out/cont.log" "$out/load.log" <<'PY'
import re, sys

cont_crc, load_crc, cont_log, load_log = sys.argv[1:5]

cont = dict(line.split() for line in open(cont_crc) if line.strip())
load = dict(line.split() for line in open(load_crc) if line.strip())
compared = 0
for frame in range(7, 21):
    key = str(frame)
    if key not in cont or key not in load:
        sys.exit(f"FAIL save_locoset missing frame {key}")
    if cont[key] != load[key]:
        sys.exit(f"FAIL save_locoset CRC mismatch at frame {key}: {cont[key]} != {load[key]}")
    compared += 1

pattern = re.compile(r"^TEST frame 10: object \d+ (\S+) .* set (-?\d+) locomotor (\S+)")

def parse_sets(path):
    found = {}
    for raw in open(path, errors="replace"):
        m = pattern.match(raw.strip())
        if m:
            found[m.group(1)] = (int(m.group(2)), m.group(3).split(":", 1)[0])
    return found

cont_sets = parse_sets(cont_log)
load_sets = parse_sets(load_log)
expected = {
    "ElvenBanner": (11, "HumanLocomotor"),
    "RohanRohirrimBanner": (8, "HorseLocomotor"),
}
for name, want in expected.items():
    if cont_sets.get(name) != want:
        sys.exit(f"FAIL save_locoset straight {name}: got {cont_sets.get(name)}, expected {want}")
    if load_sets.get(name) != want:
        sys.exit(f"FAIL save_locoset resumed {name}: got {load_sets.get(name)}, expected {want}")

print(f"PASS save_locoset compared={compared} sets={cont_sets}")
PY
