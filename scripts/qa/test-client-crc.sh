#!/bin/sh
set -eu
export LC_ALL=C

build=$(cd "${1:?build directory required}" && pwd)
outdir=${2:?output directory required}

script_dir=$(cd "$(dirname "$0")" && pwd)
bench_cmds="$script_dir/benchmark/commands-cp1200-men-mordor.txt"
rotwk=${PKGS1_ROTWK_DATA:-/game-install/rotwk}
aotr=${PKGS1_AOTR_DATA:-/game-install/aotr}
bfme2=${PKGS1_BFME2_DATA:-/game-install/bfme2}
map="$aotr/maps/map mp druwaith iaur/map mp druwaith iaur.map"
engine="$build/GeneralsMD/GeneralsXZH"
last=300

mkdir -p "$outdir"
outdir=$(cd "$outdir" && pwd)
rm -f "$outdir"/a.* "$outdir"/b.* "$outdir"/d.* "$outdir"/plain.*
out=$(mktemp -d "$build/client-crc.XXXXXX")
trap 'rm -rf "$out"' EXIT
export HOME="$out/home" XDG_DATA_HOME="$out/data" XDG_CONFIG_HOME="$out/config" XDG_CACHE_HOME="$out/cache" XDG_RUNTIME_DIR="$out/runtime"
mkdir -p -m 700 "$HOME" "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$XDG_RUNTIME_DIR"
export SDL_AUDIO_DRIVER=dummy GENERALSX_TEST_FIXED_CLOCK=0
export LD_LIBRARY_PATH=$(find "$build" -path "$build/bench" -prune -o -path "$build/match" -prune -o -path "$build/ccrc" -prune -o -name '*.so*' -printf '%h\n' | sort -u | paste -sd :)

awk -v last="$last" '$1 < last && $2 != "quit"' "$bench_cmds" > "$out/commands.txt"
printf '%s quit - - 0\n' "$last" >> "$out/commands.txt"
export GENERALSX_TEST_COMMANDS="$out/commands.txt"

run_engine() {
    tag=$1
    rc=0
    timeout --signal=INT --kill-after=10 300 "$engine" -headless -noFPSLimit -noaudio -nomusic -novideo -noshellmap \
        -mod "$aotr" -bfme2 "$bfme2" -logicRate "${LOGIC_RATE:-30}" -stepCRCLog "$outdir/$tag.steps" -file "$map" > "$outdir/$tag.log" 2>&1 || rc=$?
    [ "$rc" -eq 0 ] || echo "FAIL: run $tag exit $rc" >&2
    return "$rc"
}

cd "$rotwk"
GENERALSX_TEST_CLIENT_CRC="$outdir/a.ccrc" run_engine a &
GENERALSX_TEST_CLIENT_CRC="$outdir/b.ccrc" run_engine b &
wait
GENERALSX_TEST_CLIENT_CRC="$outdir/d.ccrc" GENERALSX_TEST_CLIENT_CRC_DETAIL=100-101 run_engine d &
run_engine plain &
wait

fail() {
    echo "FAIL client_crc: $*" >&2
    exit 1
}

for tag in a b d; do
    [ -s "$outdir/$tag.ccrc" ] || fail "no client log $tag.ccrc"
done
frames=$(awk '/^[0-9]/ && $1 >= 1 && $1 <= 299 { seen[$1] = 1 } END { n = 0; for (f = 1; f <= 299; ++f) if (f in seen) ++n; print n }' "$outdir/a.ccrc")
[ "$frames" -eq 299 ] || fail "a.ccrc has $frames of 299 frames"
cmp -s "$outdir/a.ccrc" "$outdir/b.ccrc" || fail "a.ccrc and b.ccrc differ"
grep -v '^D ' "$outdir/d.ccrc" | cmp -s - "$outdir/a.ccrc" || fail "detail run frame lines differ"
expected=$(awk '$1 == 100 { sub("n=", "", $3); print $3 }' "$outdir/a.ccrc")
details=$(grep -c '^D 100 ' "$outdir/d.ccrc" || true)
[ -n "$expected" ] && [ "$details" -eq "$expected" ] || fail "D 100 lines $details, n=$expected"
for tag in b d plain; do
    cmp -s "$outdir/a.steps" "$outdir/$tag.steps" || fail "step CRC log $tag differs"
done
echo "PASS client_crc frames=$frames identical=1"
