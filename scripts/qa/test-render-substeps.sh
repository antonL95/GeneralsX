#!/bin/sh
set -eu
export LC_ALL=C

build=$(cd "${1:?build directory required}" && pwd)
rotwk=${PKGS1_ROTWK_DATA:-/game-install/rotwk}
aotr=${PKGS1_AOTR_DATA:-/game-install/aotr}
bfme2=${PKGS1_BFME2_DATA:-/game-install/bfme2}
map="$aotr/maps/map mp druwaith iaur/map mp druwaith iaur.map"
engine="$build/GeneralsMD/GeneralsXZH"

out=$(mktemp -d "$build/render-substeps.XXXXXX")
trap 'rm -rf "$out"' EXIT
export HOME="$out/home" XDG_DATA_HOME="$out/data" XDG_CONFIG_HOME="$out/config" XDG_CACHE_HOME="$out/cache" XDG_RUNTIME_DIR="$out/runtime"
mkdir -p -m 700 "$HOME" "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$XDG_RUNTIME_DIR"
export SDL_AUDIO_DRIVER=dummy
export LD_LIBRARY_PATH=$(find "$build" -path "$build/bench" -prune -o -path "$build/match" -prune -o -name '*.so*' -printf '%h\n' | sort -u | paste -sd :)

run_engine() {
    log=$1
    crc=$2
    shift 2
    export GENERALSX_TEST_COMMANDS="$out/commands.txt"
    timeout --signal=INT --kill-after=10 120 "$engine" -headless -noFPSLimit -noaudio -nomusic -novideo -noshellmap \
        -mod "$aotr" -bfme2 "$bfme2" -stepCRCLog "$crc" -logicRate 5 -file "$map" > "$log" 2>&1
}

cd "$rotwk"

printf '5 client-frames - - 40\n20 quit - - 0\n' > "$out/commands.txt"
GENERALSX_TEST_FIXED_CLOCK=0 GENERALSX_TEST_RENDER_SUBSTEPS=4 run_engine "$out/sub.log" "$out/sub.crc"
GENERALSX_TEST_FIXED_CLOCK=0 run_engine "$out/plain.log" "$out/plain.crc"
grep -Fx 'TEST frame 20: quit' "$out/sub.log" > /dev/null
grep -Fx 'TEST frame 20: quit' "$out/plain.log" > /dev/null

python3 - "$out/sub.log" "$out/sub.crc" "$out/plain.crc" <<'PY'
import re, sys

log_path, sub_crc, plain_crc = sys.argv[1:4]
phases = {}
pattern = re.compile(r"^TEST client-frame logic=(\d+) phase=([0-9.]+)$")
for raw in open(log_path, errors="replace"):
    match = pattern.match(raw.strip())
    if match:
        phases.setdefault(int(match.group(1)), []).append(match.group(2))
expected = ["0.250", "0.500", "0.750", "1.000"]
for frame in range(6, 15):
    if phases.get(frame) != expected:
        sys.exit(f"FAIL render_substeps logic={frame} phases={phases.get(frame)}")
if open(sub_crc).read() != open(plain_crc).read():
    sys.exit("FAIL render_substeps CRC logs differ")
print("PASS render_substeps n=4")
PY
