#!/bin/sh
set -eu
export LC_ALL=C

build=$(cd "${1:?build directory required}" && pwd)
rotwk=${PKGS1_ROTWK_DATA:-/game-install/rotwk}
aotr=${PKGS1_AOTR_DATA:-/game-install/aotr}
bfme2=${PKGS1_BFME2_DATA:-/game-install/bfme2}
map="$aotr/maps/map mp druwaith iaur/map mp druwaith iaur.map"
engine="$build/GeneralsMD/GeneralsXZH"

out=$(mktemp -d "$build/logic-rate-saveload.XXXXXX")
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

printf '10 snapshot-save - - 0 rate5.sav\n30 quit - - 0\n' > "$out/cont5.txt"
printf '20 snapshot-save - - 0 afterload5.sav\n30 quit - - 0\n' > "$out/load5.txt"
run_engine "$out/cont5.log" "$out/cont5.txt" "$out/cont5.crc" -logicRate 5 -file "$map"
grep -Fx 'TEST snapshot-save frame=10 code=0' "$out/cont5.log"
grep -Fx 'TEST frame 30: quit' "$out/cont5.log"

run_engine "$out/load5.log" "$out/load5.txt" "$out/load5.crc" -logicRate 5 -loadSave rate5.sav
grep -Fx 'TEST snapshot-save frame=20 code=0' "$out/load5.log"
grep -Fx 'TEST frame 30: quit' "$out/load5.log"

save_dir=$(dirname "$(find "$XDG_DATA_HOME" "$HOME" -name 'rate5.sav' 2>/dev/null | head -n 1)")
[ -f "$save_dir/afterload5.sav" ]

python3 - "$save_dir/afterload5.sav" "$out/cont5.crc" "$out/load5.crc" <<'PY'
import struct, sys

sav_path, cont_path, load_path = sys.argv[1:4]
data = open(sav_path, "rb").read()
marker = b"\x0fCHUNK_GameState"
idx = data.find(marker)
assert idx == 0, f"unexpected CHUNK_GameState offset {idx}"
size_pos = len(marker)
block_size = struct.unpack_from("<I", data, size_pos)[0]
body_start = size_pos + 4
body_end = body_start + block_size
body = data[body_start:body_end]
assert body[0] == 5, f"expected GameState version 5, got {body[0]}"
tail = b"\x01\x00\x0a\x00logic-rate\x04\x00\x00\x00"
pos = body.rfind(tail)
assert pos != -1 and pos + len(tail) + 4 == len(body), "missing logic-rate block in afterload5.sav"
rate = struct.unpack_from("<i", body, pos + len(tail))[0]
assert rate == 5, f"expected logic rate 5 after load, got {rate}"

cont = dict(line.split() for line in open(cont_path) if line.strip())
load = dict(line.split() for line in open(load_path) if line.strip())
compared = 0
for frame in range(11, 31):
    key = str(frame)
    assert key in cont and key in load, f"missing frame {key}"
    assert cont[key] == load[key], f"5Hz CRC mismatch at frame {key}: {cont[key]} != {load[key]}"
    compared += 1
print(f"PASS test1_5hz_save_load rate={rate} compared={compared} crc30={load['30']}")
PY

printf '10 snapshot-save - - 0 rate30.sav\n30 quit - - 0\n' > "$out/cont30.txt"
printf '30 quit - - 0\n' > "$out/load30.txt"
run_engine "$out/cont30.log" "$out/cont30.txt" "$out/cont30.crc" -file "$map"
grep -Fx 'TEST snapshot-save frame=10 code=0' "$out/cont30.log"
grep -Fx 'TEST frame 30: quit' "$out/cont30.log"

python3 - "$save_dir/rate30.sav" "$save_dir/legacy30.sav" <<'PY'
import struct, sys

src_path, dst_path = sys.argv[1:3]
data = bytearray(open(src_path, "rb").read())
marker = b"\x0fCHUNK_GameState"
assert data.startswith(marker), "missing CHUNK_GameState"
size_pos = len(marker)
block_size = struct.unpack_from("<I", data, size_pos)[0]
body_start = size_pos + 4
body_end = body_start + block_size
body = bytes(data[body_start:body_end])
expected_tail = b"\x01\x00\x0a\x00logic-rate\x04\x00\x00\x00\x1e\x00\x00\x00"
assert body[0] == 5, f"expected GameState version 5, got {body[0]}"
assert body.endswith(expected_tail), "expected 30 Hz logic-rate block at end of CHUNK_GameState"
new_body = bytes([4]) + body[1:-len(expected_tail)]
out = bytes(data[:size_pos]) + struct.pack("<I", len(new_body)) + new_body + bytes(data[body_end:])
open(dst_path, "wb").write(out)
PY

run_engine "$out/load30.log" "$out/load30.txt" "$out/load30.crc" -loadSave legacy30.sav
grep -Fx 'TEST frame 30: quit' "$out/load30.log"

python3 - "$out/cont30.crc" "$out/load30.crc" <<'PY'
import sys

cont = dict(line.split() for line in open(sys.argv[1]) if line.strip())
load = dict(line.split() for line in open(sys.argv[2]) if line.strip())
compared = 0
for frame in range(11, 31):
    key = str(frame)
    assert key in cont and key in load, f"missing frame {key}"
    assert cont[key] == load[key], f"30Hz legacy CRC mismatch at frame {key}: {cont[key]} != {load[key]}"
    compared += 1
print(f"PASS test2_legacy_save_loads_at_30 compared={compared} crc30={load['30']}")
PY
