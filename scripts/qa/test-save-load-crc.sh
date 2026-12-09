#!/bin/sh
set -eu
export LC_ALL=C

usage() {
    printf '%s\n' "Usage: $0 [--only PACKAGE[,PACKAGE...]|--shard SHARD[-short|-long]] BUILD_DIR {training|high-pass|spellbook|marsh-training|marsh-stock|retail-map|zero-hour} SAVE_FRAME FRAME_COUNT" >&2
    exit 2
}

only=
shard=
if [ "${1:-}" = --only ]; then
    [ "$#" -eq 6 ] || usage
    only=$2
    [ -n "$only" ] || usage
    shift 2
elif [ "${1:-}" = --shard ]; then
    [ "$#" -eq 6 ] || usage
    shard=$2
    [ -n "$shard" ] || usage
    shift 2
elif [ "$#" -eq 6 ] && [ "$5" = --only ]; then
    only=$6
    [ -n "$only" ] || usage
    set -- "$1" "$2" "$3" "$4"
elif [ "$#" -eq 6 ] && [ "$5" = --shard ]; then
    shard=$6
    [ -n "$shard" ] || usage
    set -- "$1" "$2" "$3" "$4"
fi
[ "$#" -eq 4 ] || usage
case "$only" in *[!a-z0-9,-]*|,*|*,|*,,*) usage ;; esac
case "$shard" in *[!a-z0-9-]*) usage ;; esac
single_only=
case "$only" in
    '') ;;
    *,*) ;;
    *) single_only=1 ;;
esac

build=$(cd "$1" && pwd)
mode=$2
save_frame=$3
count=$4
for number in "$save_frame" "$count"; do
    case "$number" in ''|0*|*[!0-9]*) usage ;; esac
done
end=$((save_frame + count))
runner=$(cd "$(dirname "$0")" && pwd)/$(basename "$0")
fixtures=$(cd "$(dirname "$0")/saveload" && pwd)
registry=$fixtures
if [ ! -d "$registry/packages" ] && [ -f "$build/CMakeCache.txt" ]; then
    source_dir=$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$build/CMakeCache.txt")
    registry=$source_dir/scripts/qa/saveload
fi

case "$mode" in
    training|high-pass|spellbook|retail-map|zero-hour) fixture_mode=$mode ;;
    marsh-training|marsh-stock) fixture_mode=marsh ;;
    *) usage ;;
esac

window=$registry/packages/$only/$fixture_mode.window
if [ -n "$single_only" ] && [ "${PKGS1_FULL_RANGE:-}" != 1 ] && [ -f "$window" ]; then
    {
        read -r window_save window_end extra &&
            [ -z "$extra" ] &&
            case "$window_save:$window_end" in
                :*|*:|0*|*:0*|*[!0-9:]*) false ;;
                *) [ "$window_save" -lt "$window_end" ] ;;
            esac
    } < "$window" || {
        printf 'Invalid standalone fixture window %s. Expected positive SAVE_FRAME and MINIMUM_END_FRAME.\n' "$window" >&2
        exit 2
    }
    save_frame=$window_save
    [ "$end" -ge "$window_end" ] || end=$window_end
    count=$((end - save_frame))
fi

group=
case "$shard" in
    *-short|*-long) group=${shard##*-}; shard_tag_name=$shard; shard=${shard%-*} ;;
    *) shard_tag_name=$shard ;;
esac

package_frames() {
    sh "$registry/end-frame.sh" "$registry" "$fixture_mode" "$1" "$save_frame" "$((save_frame + count))"
}

shard_file=$registry/$fixture_mode-shards.txt
shard_list=
if [ -n "$shard" ]; then
    if [ ! -f "$shard_file" ]; then
        printf 'No shard table %s for %s\n' "$shard_file" "$mode" >&2
        exit 2
    fi
    shard_list=$(awk 'NF >= 2 { if (!seen[$1]++) out = (out ? out " " : "") $1 } END { print out }' "$shard_file")
    case " $shard_list " in
        *" $shard "*) ;;
        *) printf 'Unknown shard %s in %s\n' "$shard" "$shard_file" >&2; exit 2 ;;
    esac
fi

package_in_shard() {
    awk -v target="$shard" -v pkg="$1" '
        NF >= 2 {
            if (!seen[$1]++) shards[++n] = $1
            if ($2 == pkg) assigned = $1
        }
        END {
            if (assigned == "") {
                h = 0
                for (i = 1; i <= length(pkg); ++i) {
                    c = substr(pkg, i, 1)
                    h = (h * 31 + index("abcdefghijklmnopqrstuvwxyz0123456789-", c)) % 1000003
                }
                assigned = shards[(h % n) + 1]
            }
            exit (assigned == target ? 0 : 1)
        }
    ' "$shard_file"
}

packages=
skipped=
group_end=0
outside_group=
listed=
set --
for directory in "$registry"/packages/*; do
    [ -d "$directory" ] || continue
    name=${directory##*/}
    case " $listed " in
        *" $name "*)
            printf 'Package directory listed twice at %s, using it once: %s\n' "$(date -u +%H:%M:%SZ)" "$name" >&2
            continue
            ;;
    esac
    listed="$listed $name"
    if [ -n "$only" ]; then
        case ",$only," in
            *,"$name",*) ;;
            *) continue ;;
        esac
    fi
    if [ -n "$shard" ] && ! package_in_shard "$name"; then
        continue
    fi
    if [ -n "$group" ]; then
        found=
        for extension in txt ini cash sh env; do
            [ ! -f "$directory/$fixture_mode.$extension" ] || found=1
        done
        [ -n "$found" ] || continue
        frames=$(package_frames "$name")
        own_end=${frames% *}
        if [ "${frames#* }" != "$group" ]; then
            outside_group=1
            continue
        fi
        [ "$own_end" -le "$group_end" ] || group_end=$own_end
    fi
    if [ "$mode" = retail-map ] && [ -f "$directory/retail-map.map" ]; then
        needed=$(cat "$directory/retail-map.map")
        requested=${PKGS1_RETAIL_MAP:?Retail map path required}
        if [ "$(printf '%s' "$needed" | tr '[:upper:]' '[:lower:]')" != "$(printf '%s' "$requested" | tr '[:upper:]' '[:lower:]')" ]; then
            printf 'Skipped package %s: it needs map %s, PKGS1_RETAIL_MAP is %s\n' "$name" "$needed" "$requested" >&2
            skipped=1
            continue
        fi
    fi
    if [ "$mode" = spellbook ] && [ -z "$only" ]; then
        for file in "$directory"/training.ini "$directory"/training.txt "$directory"/training.cash; do
            [ ! -f "$file" ] || set -- "$@" "$file"
        done
    fi
    for file in "$directory"/*.gdb; do
        if [ -e "$file" ]; then
            printf 'The runner no longer reads gdb fixtures, convert to an env file: %s\n' "$file" >&2
            exit 2
        fi
    done
    found=
    for extension in txt ini cash sh env; do
        file=$directory/$fixture_mode.$extension
        if [ -f "$file" ]; then
            found=1
            case "$extension" in txt|ini|cash) set -- "$@" "$file" ;; esac
        fi
    done
    if [ -n "$found" ]; then
        case "$name" in
            *[!a-z0-9-]*) printf 'Invalid fixture package directory: %s\n' "$directory" >&2; exit 2 ;;
        esac
        packages="${packages:+$packages }$name"
        if [ -n "$single_only" ]; then
            for file in "$directory"/"$fixture_mode"-alone.txt "$directory"/"$fixture_mode"-alone.ini; do
                [ ! -f "$file" ] || set -- "$@" "$file"
            done
        fi
    fi
done
if [ -z "$packages" ] && [ -n "$outside_group" ]; then
    printf 'No packages in shard %s group %s\n' "$shard" "$group"
    exit 0
fi
if [ -z "$packages" ] && { [ -n "$only" ] || { [ "$mode" != zero-hour ] && [ -z "$skipped" ]; }; }; then
    printf 'No fixture package %s for %s\n' "${only:-${shard:+shard $shard}}" "$mode" >&2
    exit 2
fi
if [ "$#" -gt 0 ]; then
    awk -f "$registry/validate-packages.awk" "$@"
fi

if [ -n "$group" ]; then
    end=$group_end
elif [ -n "$single_only" ] && [ "${PKGS1_FULL_RANGE:-}" != 1 ] && { [ "$mode" = training ] || [ "$mode" = high-pass ]; }; then
    frames=$(package_frames "$only")
    end=${frames% *}
fi
printf 'Frames %s to %s\n' "$save_frame" "$end" >&2

out=${PKGS1_STATE_DIR:-}
if [ -n "$out" ]; then
    mkdir -p "$out"
    out=$(cd "$out" && pwd)
else
    out=$(mktemp -d "$build/pkgs1-$mode${shard:+-shard$shard_tag_name}.XXXXXX")
fi
printf '%s\n' "$out"

export XDG_DATA_HOME="$out/data" XDG_CONFIG_HOME="$out/config"
export PKGS1_BUILD_DIR="$build"
export XDG_CACHE_HOME="$out/cache" XDG_RUNTIME_DIR="$out/runtime" SDL_AUDIO_DRIVER=dummy
export LD_LIBRARY_PATH=$(find "$build" -name '*.so*' -printf '%h\n' | sort -u | paste -sd :)
mkdir -p -m 700 "$XDG_RUNTIME_DIR"
work=${PKGS1_ROTWK_DATA:-/game-install/rotwk}
aotr=${PKGS1_AOTR_DATA:-/game-install/aotr}
bfme2=${PKGS1_BFME2_DATA:-/game-install/bfme2}
engine="$build/GeneralsMD/GeneralsXZH"

copy_map() {
    map_name=$1
    package=$2
    folder=$(printf '%s' "$map_name" | tr '[:upper:]' '[:lower:]')
    mapdir="$XDG_DATA_HOME/GeneralsX/GeneralsZH/Maps/$folder"
    mkdir -p "$mapdir"
    map="$mapdir/$folder.map"
    cp "$package/$map_name.map" "$map"
    cp "$package/map.ini" "$mapdir/"
    if [ -f "$package/map.str" ]; then
        cp "$package/map.str" "$mapdir/"
    fi
}

mapdir=
: > "$out/start.env"
: > "$out/resume.env"
case "$mode" in
    training|spellbook|marsh-training)
        copy_map 'AotR Training Grounds' "$aotr/UserData/Maps/AotR Training Grounds"
        ;;
    high-pass)
        map='maps/map mp high pass/map mp high pass.map'
        for file do
            case "$file" in
                *.ini) copy_map 'map mp high pass' "$aotr/maps/map mp high pass"; break ;;
            esac
        done
        ;;
    marsh-stock)
        copy_map 'map mp druwaith iaur' "${PKGS1_DRUWAITH_DATA:-"$aotr/maps/map mp druwaith iaur"}"
        ;;
    retail-map)
        map=${PKGS1_RETAIL_MAP:?Retail map path required}
        ;;
    zero-hour)
        work=${PKGS1_ZERO_HOUR_DATA:?Zero Hour game directory required}
        map=${PKGS1_ZERO_HOUR_MAP:?Zero Hour map required}
        ;;
esac

case "$mode" in
    training|spellbook|marsh-*)
        cat "$fixtures/training.env" > "$out/start.env"
        cat "$fixtures/training-resume.env" > "$out/resume.env"
        ;;
esac

append_ini() {
    if [ -z "$mapdir" ]; then
        printf 'Map INI overlays are unavailable for %s\n' "$mode" >&2
        return 1
    fi
    printf '\n' >> "$mapdir/map.ini"
    cat "$1" >> "$mapdir/map.ini"
}

append_commands() {
    awk -v end="$end" 'NF && $1 <= end && $2 != "quit" && $2 != "xpcrc"' "$1" >> "$out/commands.txt"
}

: > "$out/commands.txt"
for file do
    case "$file" in
        *.ini) append_ini "$file" ;;
        *.txt) append_commands "$file" ;;
    esac
done

if [ "$mode" = training ] && [ -z "$only" ]; then
    [ ! -f "$fixtures/training.ini" ] || append_ini "$fixtures/training.ini"
    [ ! -f "$fixtures/training.txt" ] || append_commands "$fixtures/training.txt"
    [ -z "${PKGS1_TRAINING_EXTRA_INI:-}" ] || append_ini "$PKGS1_TRAINING_EXTRA_INI"
    [ -z "${PKGS1_TRAINING_EXTRA_COMMANDS:-}" ] || append_commands "$PKGS1_TRAINING_EXTRA_COMMANDS"
    if [ -n "${PKGS1_TRAINING_EXTRA_ENV:-}" ]; then
        cat "$PKGS1_TRAINING_EXTRA_ENV" >> "$out/start.env"
    fi
fi

package_step() {
    script=$registry/packages/$1/$fixture_mode.sh
    shift
    if [ -f "$script" ]; then
        sh "$registry/package-step.sh" "$script" "$1" "$out" "$save_frame" "$end" "${2:-continue}"
    fi
}

for name in $packages; do
    prefix=$registry/packages/$name/$fixture_mode
    if [ -f "$prefix.env" ]; then
        cat "$prefix.env" >> "$out/start.env"
    fi
    if [ -f "$prefix-resume.env" ]; then
        cat "$prefix-resume.env" >> "$out/resume.env"
    fi
    package_step "$name" prepare >> "$out/commands.txt"
done

diag=${PKGS1_DIAGNOSTICS:-"$save_frame,$((save_frame + 1))"}
{
    printf '%s\n' "$diag" | tr ',' '\n' | awk -v end="$end" '/^[0-9]+$/ && $1 <= end {print $1, "snapshot-crc - - 0"; print $1, "logall - - 0"}'
    if [ "$fixture_mode" = training ]; then
        { printf '%s\n' "$diag" | tr ',' '\n'; seq 10 10 "$end"; } |
            awk -v end="$end" -v objects="${PKGS1_COMMAND_POINT_OBJECTS:-}" '
                /^[0-9]+$/ && $1 <= end && !seen[$1]++ {
                    print $1, "cp-cap Player_1 - 0" (objects != "" && $1 % 50 == 0 ? " objects" : "")
                }'
    fi
    seq "${PKGS1_CRC_START_FRAME:-$save_frame}" "$end" | awk '{ print $1, "xpcrc - - 0" }'
    printf '%s quit - - 0\n' "$end"
} >> "$out/commands.txt"
sort -sn "$out/commands.txt" > "$out/continue.txt"

awk -v frame="$save_frame" '$1 >= frame && $2 != "snapshot-path-queue"' "$out/continue.txt" > "$out/resume.txt"
parity_save="$save_frame snapshot-save - - 0 parity.sav"
if [ "$mode" = spellbook ]; then
    {
        awk -v frame="$save_frame" '
            $1 < frame && $2 != "snapshot-save" && $2 != "xpcrc" && $2 != "snapshot-crc" && $2 != "logall" && $2 != "quit"
            $1 == frame && $2 == "snapshot-path-queue"
        ' "$out/continue.txt"
        printf '%s\n' "$parity_save"
        printf '%s quit - - 0\n' "$((save_frame + 1))"
    } > "$out/save.txt"
else
    awk -v frame="$save_frame" -v save="$parity_save" '
        FNR == 1 { ++pass }
        pass == 1 { if ($1 == frame && $2 == "snapshot-path-queue") queued[++n] = $0; next }
        !written && $1 >= frame { for (i = 1; i <= n; ++i) print queued[i]; print save; written = 1 }
        $1 == frame && $2 == "snapshot-path-queue" { next }
        { print }
    ' "$out/continue.txt" "$out/continue.txt" > "$out/continue-with-save.txt"
    mv "$out/continue-with-save.txt" "$out/continue.txt"
fi

cd "$work"
run() {
    phase=$1
    env_name=$2
    shift 2
    export GENERALSX_TEST_COMMANDS="$out/$phase.txt"
    if [ "$mode" != zero-hour ]; then
        set -- -mod "$aotr" -bfme2 "$bfme2" -logicRate "${LOGIC_RATE:-30}" "$@"
    fi
    case "$phase" in
        resume) phase_engine=${PKGS1_RESUME_ENGINE:-$engine} ;;
        *) phase_engine=${PKGS1_SAVE_ENGINE:-$engine} ;;
    esac
    SAVE_LOAD_PHASE=$phase sh "$fixtures/run-engine.sh" "${SAVE_LOAD_PHASE_TIMEOUT:-900}" "$out/$env_name.env" -- \
        "$phase_engine" -headless -noFPSLimit -noaudio -nomusic -novideo -noshellmap "$@" > "$out/$phase.log" 2>&1 || {
        tail -40 "$out/$phase.log" >&2
        grep '^Phase timeout:' "$out/$phase.log" || :
        return 1
    }
}
expect() {
    grep -Fx "$2" "$out/$1.log" || {
        tail -40 "$out/$1.log" >&2
        return 1
    }
}
expect_unchanged_by_save() {
    awk -v frame="frame=$save_frame" '
        $1 == "TEST" && $2 == "snapshot-save-crc" && $3 == frame {
            split($4, before, "=")
            split($5, after, "=")
            seen = 1
            if (before[2] != after[2]) { print "Writing the save changed the game: " $0; changed = 1 }
        }
        END {
            if (!seen) print "No CRC pair around the save at " frame
            exit (!seen || changed)
        }
    ' "$out/$1.log" >&2
}

shard_tag=${shard:+ [shard $shard_tag_name]}

check_package_step() {
    if check_output=$(package_step "$@" 2>&1); then
        [ -z "$check_output" ] || printf '%s\n' "$check_output"
    else
        check_status=$?
        printf 'Package assertion failed%s: %s (%s%s)\n' "$shard_tag" "$1" "$2" "${3:+ $3}" >&2
        [ -z "$check_output" ] || printf '%s\n' "$check_output" >&2
        return "$check_status"
    fi
}

rerun_alone() {
    rerun_status=0
    PKGS1_STATE_DIR="$2" sh "$runner" --only "$1" "$build" "$mode" "$save_frame" "$count" > "$2/result.log" 2>&1 || rerun_status=$?
    printf '%s\n' "$rerun_status" > "$2/status"
}

rerun_all() {
    limit=${PKGS1_RERUN_JOBS:-3}
    running=
    for name in $failed; do
        mkdir -p "$out/only-$name"
        rerun_alone "$name" "$out/only-$name" &
        running="${running:+$running }$!"
        set -- $running
        if [ "$#" -ge "$limit" ]; then
            wait "$1"
            shift
            running=$*
        fi
    done
    wait
}

check_packages() {
    failed=
    diverged=
    unreportable=
    assertions=
    for name in $packages; do
        if check_package_step "$name" check "$1" && check_package_step "$name" check resume; then
            check_package_step "$name" compare && continue
            diverged="$diverged $name"
        elif [ "$?" -ne 1 ]; then
            unreportable="$unreportable $name"
        fi
        failed="${failed:+$failed }$name"
    done
    if [ -z "$only" ]; then
        rerun_all
    fi
    hard=
    for name in $failed; do
        if [ -z "$only" ]; then
            isolated=$out/only-$name
            if [ "$(cat "$isolated/status")" = 0 ]; then
                case " $diverged " in
                    *" $name "*)
                        printf 'Save divergence only when combined%s: %s (%s)\n' "$shard_tag" "$name" "$isolated" >&2
                        hard="${hard:+$hard }$name"
                        ;;
                    *)
                        printf 'Fixture interference (warning)%s: %s passes alone and fails an assertion combined (%s)\n' "$shard_tag" "$name" "$isolated" >&2
                        ;;
                esac
                continue
            fi
            if [ "$(cat "$isolated/status")" != 1 ] ||
               [ "$(tail -n 1 "$isolated/result.log")" != "Fixture assertion only: $name" ]; then
                unreportable="$unreportable $name"
            fi
            printf 'Fixture failed both alone and combined%s: %s (%s)\n' "$shard_tag" "$name" "$isolated" >&2
        else
            printf 'Fixture failed: %s (%s)\n' "$name" "$out" >&2
        fi
        hard="${hard:+$hard }$name"
        case " $diverged $unreportable " in
            *" $name "*) ;;
            *) assertions="${assertions:+$assertions }$name" ;;
        esac
    done
    [ -z "$hard" ]
}

if [ "$mode" = spellbook ]; then
    run save start -file "$map"
    expect save "TEST snapshot-save frame=$save_frame code=0"
    for name in $packages; do
        package_step "$name" after_save
    done
    run resume resume -loadsave parity.sav
    expect resume "TEST frame $end: quit"
    check_packages save
    exit
fi

run continue start -file "$map"
expect continue "TEST snapshot-save frame=$save_frame code=0"
expect_unchanged_by_save continue
expect continue "TEST frame $end: quit"
sed "/^TEST snapshot-save frame=$save_frame code=/q" "$out/continue.log" > "$out/save.log"
run resume resume -loadsave parity.sav
expect resume "TEST frame $end: quit"

command_points_over=0
if [ "$fixture_mode" = training ]; then
    for phase in continue resume; do
        awk -v phase="$phase" -v tag="$shard_tag" '
            /^TEST command-points frame=[0-9]+ player=Player_1 used=-?[0-9]+ total=-?[0-9]+ maximum=-?[0-9]+$/ {
                ++checked
                split($3, f, "="); split($5, u, "="); split($6, t, "="); split($7, m, "=")
                if (u[2] + 0 > t[2] + 0 || u[2] + 0 > m[2] + 0) {
                    if (!over++) first = "used=" u[2] " total=" t[2] " maximum=" m[2] " frame=" f[2]
                    if (u[2] + 0 > peak) { peak = u[2] + 0; peakFrame = f[2] }
                }
            }
            END {
                if (!checked) { printf "No Player_1 command point samples in %s\n", phase; exit 1 }
                if (over)
                    printf "Player_1 command points over cap%s: %s (%s, peak used=%d at frame %s, %d of %d samples over)\n", tag, first, phase, peak, peakFrame, over, checked
                exit (over > 0)
            }
        ' "$out/$phase.log" >&2 || command_points_over=1
    done
fi

fixtures_failed=0
check_packages continue || fixtures_failed=1
if [ -n "$assertions" ]; then
    printf 'Fixture assertion candidates: %s\n' "$assertions"
fi

for phase in continue resume; do
    awk -v first="$save_frame" -v last="$end" '
        /^TEST xp-crc frame=[0-9]+ crc=[0-9A-F]+$/ {
            split($3, f, "=")
            if (f[2] < first) next
            if (f[2] != first + count++ || length($4) != 12) exit 1
            print f[2], $4
        }
        END {if (count != last - first + 1) exit 1}
    ' "$out/$phase.log" > "$out/$phase.crc"
done
paste "$out/continue.crc" "$out/resume.crc" | awk '
    $1 != $3 || $2 != $4 { if (!different++) print "First mismatch", $0 }
    END { print "Compared " NR " frames. Differences " different + 0; exit (different > 0) }
'
[ "$command_points_over" = 0 ] || exit 1
[ "$fixtures_failed" = 1 ] || exit 0
if [ "$assertions" = "$hard" ]; then
    printf 'Fixture assertion only: %s\n' "$hard"
fi
exit 1
