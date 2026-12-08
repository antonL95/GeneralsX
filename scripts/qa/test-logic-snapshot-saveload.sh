#!/bin/sh
set -eu
export LC_ALL=C

build=$(cd "${1:?build directory required}" && pwd)
rotwk=${PKGS1_ROTWK_DATA:-/game-install/rotwk}
aotr=${PKGS1_AOTR_DATA:-/game-install/aotr}
bfme2=${PKGS1_BFME2_DATA:-/game-install/bfme2}
map="$aotr/maps/map mp druwaith iaur/map mp druwaith iaur.map"
engine=${LOGIC_SNAPSHOT_ENGINE:-"$build/GeneralsMD/GeneralsXZH"}

out=$(mktemp -d "$build/logic-snapshot-saveload.XXXXXX")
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

for rate in 5 30; do
    sav="snap${rate}.sav"
    printf '10 snapshot-save - - 0 %s\n30 quit - - 0\n' "$sav" > "$out/cont${rate}.txt"
    printf '10 logic-snapshot - - 0\n11 logic-snapshot - - 0\n30 quit - - 0\n' > "$out/load${rate}.txt"

    if [ "$rate" -eq 5 ]; then
        run_engine "$out/cont${rate}.log" "$out/cont${rate}.txt" "$out/cont${rate}.crc" -logicRate 5 -file "$map"
        run_engine "$out/load${rate}.log" "$out/load${rate}.txt" "$out/load${rate}.crc" -logicRate 5 -loadSave "$sav"
    else
        run_engine "$out/cont${rate}.log" "$out/cont${rate}.txt" "$out/cont${rate}.crc" -file "$map"
        run_engine "$out/load${rate}.log" "$out/load${rate}.txt" "$out/load${rate}.crc" -loadSave "$sav"
    fi

    grep -Fx 'TEST snapshot-save frame=10 code=0' "$out/cont${rate}.log" > /dev/null
    grep -Fx 'TEST frame 30: quit' "$out/cont${rate}.log" > /dev/null
    grep -Fx 'TEST frame 30: quit' "$out/load${rate}.log" > /dev/null

    sav_path=$(find "$XDG_DATA_HOME" "$HOME" -name "$sav" 2>/dev/null | head -n 1)
    [ -f "$sav_path" ]

    python3 - "$rate" "$sav_path" "$out/cont${rate}.crc" "$out/load${rate}.crc" "$out/load${rate}.log" <<'PY'
import re, struct, sys

rate = int(sys.argv[1])
sav_path, cont_path, load_path, load_log_path = sys.argv[2:6]

data = open(sav_path, "rb").read()
marker = b"\x0fCHUNK_GameState"
if not data.startswith(marker):
    sys.exit(f"FAIL logic_snapshot_saveload rate={rate} missing CHUNK_GameState")
size_pos = len(marker)
block_size = struct.unpack_from("<I", data, size_pos)[0]
body = data[size_pos + 4 : size_pos + 4 + block_size]
if body[0] != 5:
    sys.exit(f"FAIL logic_snapshot_saveload rate={rate} expected GameState version 5, got {body[0]}")

cont = dict(line.split() for line in open(cont_path) if line.strip())
load = dict(line.split() for line in open(load_path) if line.strip())
compared = 0
for frame in range(11, 31):
    key = str(frame)
    if key not in cont or key not in load:
        sys.exit(f"FAIL logic_snapshot_saveload rate={rate} missing frame {key}")
    if cont[key] != load[key]:
        sys.exit(f"FAIL logic_snapshot_saveload rate={rate} CRC mismatch at frame {key}: {cont[key]} != {load[key]}")
    compared += 1

lines = {}
pattern = re.compile(r"^TEST logic-snapshot frame=(\d+) id=(\d+) previous=(\d+) current=(\d+) no_previous=(\d+)$")
for raw in open(load_log_path, errors="replace"):
    m = pattern.match(raw.strip())
    if m:
        lines[int(m.group(1))] = tuple(int(m.group(i)) for i in range(2, 6))

if 10 not in lines or 11 not in lines:
    sys.exit(f"FAIL logic_snapshot_saveload rate={rate} missing TEST logic-snapshot lines (got frames {sorted(lines)})")

id10, prev10, cur10, noprev10 = lines[10]
id11, prev11, cur11, noprev11 = lines[11]
if not (prev10 == 10 and cur10 == 10 and noprev10 == 1):
    sys.exit(f"FAIL logic_snapshot_saveload rate={rate} unexpected frame 10 line: {lines[10]}")
if not (id11 == id10 and prev11 == 10 and cur11 == 11 and noprev11 == 0):
    sys.exit(f"FAIL logic_snapshot_saveload rate={rate} unexpected frame 11 line: {lines[11]}")

print(f"PASS logic_snapshot_saveload rate={rate} compared={compared}")
PY
done
