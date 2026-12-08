#!/bin/sh
set -eu
export LC_ALL=C

build=$(cd "${1:?build directory required}" && pwd)
rotwk=${PKGS1_ROTWK_DATA:-/game-install/rotwk}
aotr=${PKGS1_AOTR_DATA:-/game-install/aotr}
bfme2=${PKGS1_BFME2_DATA:-/game-install/bfme2}
map="$aotr/maps/map mp druwaith iaur/map mp druwaith iaur.map"
engine="$build/GeneralsMD/GeneralsXZH"

out=$(mktemp -d "$build/logic-audio-saveload.XXXXXX")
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

compare() {
    python3 - "$1" "$2" "$3" <<'PY'
import sys

rate, cont_path, load_path = sys.argv[1:4]
cont = dict(line.split() for line in open(cont_path) if line.strip())
load = dict(line.split() for line in open(load_path) if line.strip())
compared = 0
for frame in range(11, 31):
    key = str(frame)
    assert key in cont and key in load, f"missing frame {key}"
    assert cont[key] == load[key], f"{rate}Hz CRC mismatch at frame {key}: {cont[key]} != {load[key]}"
    compared += 1
print(f"PASS logic_audio_saveload rate={rate} compared={compared}")
PY
}

cd "$rotwk"

for rate in 5 30; do
    if [ "$rate" = 30 ]; then rate_args=; else rate_args="-logicRate $rate"; fi
    printf '10 snapshot-save - - 0 audio%s.sav\n12 logic-audio - - 0 shared\n30 quit - - 0\n' "$rate" > "$out/cont$rate.txt"
    printf '15 logic-audio - - 0 handle\n30 quit - - 0\n' > "$out/load$rate.txt"
    # shellcheck disable=SC2086
    run_engine "$out/cont$rate.log" "$out/cont$rate.txt" "$out/cont$rate.crc" $rate_args -file "$map"
    grep -Fx 'TEST snapshot-save frame=10 code=0' "$out/cont$rate.log"
    grep -Fx 'TEST logic-audio shared unchanged=1' "$out/cont$rate.log"
    grep -Fx 'TEST frame 30: quit' "$out/cont$rate.log"
    # shellcheck disable=SC2086
    run_engine "$out/load$rate.log" "$out/load$rate.txt" "$out/load$rate.crc" $rate_args -loadSave "audio$rate.sav"
    handle=$(grep -E '^TEST logic-audio handle=(real|logic|none)$' "$out/load$rate.log" | head -n 1 | sed 's/.*handle=//')
    case "$handle" in
        real) ;;
        none) echo "no logic module saves an audio handle, handle=none accepted" ;;
        *) echo "FAIL: logic-audio handle line is '${handle:-missing}' at ${rate} Hz" >&2; exit 1 ;;
    esac
    grep -Fx 'TEST frame 30: quit' "$out/load$rate.log"
    compare "$rate" "$out/cont$rate.crc" "$out/load$rate.crc"
done
