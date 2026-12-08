#!/bin/sh
set -eu
export LC_ALL=C

build=$(cd "${1:?build directory required}" && pwd)
outdir=${2:?output directory required}
name=${3:?output name required}
movie=${4:-movieCredits}

aotr=/game-install/aotr
bfme2=/game-install/bfme2
map="$aotr/maps/map mp druwaith iaur/map mp druwaith iaur.map"
engine="$build/GeneralsMD/GeneralsXZH"

mkdir -p "$outdir"
out=$(mktemp -d "$build/video-skip.XXXXXX")
trap 'rm -rf "$out"' EXIT
export HOME="$out/home" XDG_DATA_HOME="$out/data" XDG_CONFIG_HOME="$out/config" XDG_CACHE_HOME="$out/cache" XDG_RUNTIME_DIR="$out/runtime"
mkdir -p -m 700 "$HOME" "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$XDG_RUNTIME_DIR"
export SDL_VIDEO_DRIVER=x11 SDL_AUDIO_DRIVER=dummy LP_NUM_THREADS=3
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
export LD_LIBRARY_PATH=$(find "$build" -path "$build/bench" -prune -o -path "$build/match" -prune -o -name '*.so*' -printf '%h\n' | sort -u | paste -sd :)

printf '40 video-skip - - 30 %s\n80 quit - - 0\n' "$movie" > "$out/commands.txt"
export GENERALSX_TEST_COMMANDS="$out/commands.txt"

cd /game-install/rotwk
status=0
timeout --signal=INT --kill-after=10 300 xvfb-run -a -s "-screen 0 1280x720x24" \
    "$engine" -win -xres 1280 -yres 720 -noFPSLimit -noaudio -nomusic -noshellmap \
    -mod "$aotr" -bfme2 "$bfme2" -file "$map" "$@" > "$out/run.log" 2>&1 || status=$?

grep -E '^TEST video-skip |^RENDER_THREAD ' "$out/run.log" > "$outdir/$name.txt" || true
if ! grep -q '^TEST video-skip ' "$outdir/$name.txt"; then
    tail -40 "$out/run.log" >&2
    echo "FAIL: no video-skip line (exit $status)" >&2
    exit 1
fi
if ! grep -Eq '^TEST video-skip frame=[0-9]+ drawn=0 played=[1-9][0-9]* playing=0$' "$outdir/$name.txt"; then
    cat "$outdir/$name.txt" >&2
    echo "FAIL: expected drawn=0, played>0 and playing=0" >&2
    exit 1
fi
cat "$outdir/$name.txt"
