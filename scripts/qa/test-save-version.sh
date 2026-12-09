#!/bin/sh
set -eu
export LC_ALL=C

build=$(cd "${1:?build directory required}" && pwd)
rotwk=${PKGS1_ROTWK_DATA:-/game-install/rotwk}
aotr=${PKGS1_AOTR_DATA:-/game-install/aotr}
bfme2=${PKGS1_BFME2_DATA:-/game-install/bfme2}
map="$aotr/maps/map mp druwaith iaur/map mp druwaith iaur.map"
engine="$build/GeneralsMD/GeneralsXZH"

out=$(mktemp -d "$build/save-version.XXXXXX")
trap 'rm -rf "$out"' EXIT
export HOME="$out/home" XDG_DATA_HOME="$out/data" XDG_CONFIG_HOME="$out/config" XDG_CACHE_HOME="$out/cache" XDG_RUNTIME_DIR="$out/runtime"
mkdir -p -m 700 "$HOME" "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$XDG_RUNTIME_DIR"
export SDL_AUDIO_DRIVER=dummy
export LD_LIBRARY_PATH=$(find "$build" -path "$build/bench" -prune -o -path "$build/match" -prune -o -name '*.so*' -printf '%h\n' | sort -u | paste -sd :)

userdata="$XDG_DATA_HOME/GeneralsX/GeneralsZH"
mkdir -p "$userdata/Replays" "$userdata/Save"

status=0
run_engine() {
    log=$1
    cmd=$2
    crc=$3
    shift 3
    export GENERALSX_TEST_COMMANDS="$cmd"
    status=0
    timeout --signal=INT --kill-after=10 120 "$engine" -headless -noFPSLimit -noaudio -nomusic -novideo -noshellmap \
        -mod "$aotr" -bfme2 "$bfme2" -stepCRCLog "$crc" "$@" > "$log" 2>&1 || status=$?
}

no_signal() {
    ! grep -q 'received signal\|Segmentation' "$1"
}

cd "$rotwk"

printf '10 snapshot-save - - 0 new6.sav\n30 quit - - 0\n' > "$out/save6.txt"
run_engine "$out/save6.log" "$out/save6.txt" "$out/save6.crc" -file "$map"
grep -Fx 'TEST snapshot-save frame=10 code=0' "$out/save6.log"
printf '30 quit - - 0\n' > "$out/quit.txt"
run_engine "$out/load6.log" "$out/quit.txt" "$out/load6.crc" -loadSave new6.sav
grep -Fx 'TEST frame 30: quit' "$out/load6.log"
no_signal "$out/load6.log"
echo "PASS save written by this build loads"

printf '10 snapshot-save - - 0 old5.sav\n30 quit - - 0\n' > "$out/save5.txt"
GENERALSX_TEST_GAME_STATE_SAVE_VERSION=5 run_engine "$out/save5.log" "$out/save5.txt" "$out/save5.crc" -file "$map"
grep -Fx 'TEST snapshot-save frame=10 code=0' "$out/save5.log"
run_engine "$out/load5.log" "$out/quit.txt" "$out/load5.crc" -loadSave old5.sav
grep -Fx "Refusing to load save 'old5.sav': written by an older build; this build loads only saves it wrote itself" "$out/load5.log"
[ "$status" -lt 128 ]
no_signal "$out/load5.log"
echo "PASS save of version 5 is refused"

survey="$userdata/Maps/aotr training grounds"
package="$aotr/UserData/Maps/AotR Training Grounds"
mkdir -p "$survey"
cp "$package/AotR Training Grounds.map" "$survey/aotr training grounds.map"
cp "$package/map.ini" "$survey/"
[ ! -f "$package/map.str" ] || cp "$package/map.str" "$survey/"
training="$survey/aotr training grounds.map"

record_replay() {
    tag=$1
    rm -f "$userdata/Replays"/*.rep
    export GENERALSX_RETAIL_SKIRMISH_AI=brutal
    run_engine "$out/$tag.log" "$out/quit-replay.txt" "$out/$tag.steps" -file "$training"
    rep=$(find "$userdata/Replays" -name '*.rep' | head -n 1)
    [ -n "$rep" ]
    cp "$rep" "$out/$tag.rep"
}

printf '120 quit - - 0\n' > "$out/quit-replay.txt"
GENERALSX_TEST_REPLAY_LOGIC_RATE=30 record_replay old
cp "$out/old.rep" "$userdata/Replays/old.rep"
run_engine "$out/playold.log" "$out/quit.txt" "$out/playold.steps" -replay "$userdata/Replays/old.rep"
grep -F "Refusing to play replay '" "$out/playold.log" | grep -F "': recorded by an older build; this build plays only 5 Hz replays"
no_signal "$out/playold.log"
echo "PASS replay recorded at 30 Hz is refused"

record_replay new
cp "$out/new.rep" "$userdata/Replays/new.rep"
run_engine "$out/playnew.log" "$out/quit.txt" "$out/playnew.steps" -replay "$userdata/Replays/new.rep"
[ "$status" -eq 0 ]
no_signal "$out/playnew.log"
awk '$1 >= 0 && $1 <= 119' "$out/new.steps" > "$out/new.cut"
awk '$1 >= 0 && $1 <= 119' "$out/playnew.steps" > "$out/playnew.cut"
[ "$(wc -l < "$out/new.cut")" -eq 120 ]
cmp -s "$out/new.cut" "$out/playnew.cut"
echo "PASS replay recorded by this build plays with equal steps"
