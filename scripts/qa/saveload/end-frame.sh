#!/bin/sh
set -eu
export LC_ALL=C

if [ "$#" -ne 5 ]; then
    printf 'Usage: %s SAVELOAD_DIR MODE PACKAGE SAVE_FRAME LAST_FRAME\n' "$0" >&2
    exit 2
fi

directory=$1/packages/$3
mode=$2
save_frame=$4
last=$5
margin=60
resume_span=120
short_group_last_frame=700

if [ -f "$directory/$mode.end" ]; then
    end=$(cat "$directory/$mode.end")
    case "$end" in ''|0*|*[!0-9]*) printf 'Invalid end frame in %s\n' "$directory/$mode.end" >&2; exit 2 ;; esac
else
    set --
    for file in "$directory/$mode.txt" "$directory/$mode-alone.txt" "$directory"/commands.txt; do
        [ ! -f "$file" ] || set -- "$@" "$file"
    done
    for file in "$directory/$mode.sh" "$directory/$mode.env" "$directory/$mode-resume.env" "$directory"/*.awk; do
        [ ! -f "$file" ] || set -- "$@" "$file"
    done
    end=0
    if [ "$#" -gt 0 ]; then
        end=$(awk -v last="$last" -v margin="$margin" '
            function consider(value) {
                if (value + 0 <= last && value + 0 > latest) latest = value + 0
            }
            FILENAME ~ /\.txt$/ {
                if ($1 ~ /^[0-9]+$/) consider($1)
                next
            }
            {
                count = split($0, words, /[^A-Za-z0-9_.]+/)
                for (i = 1; i <= count; ++i) {
                    gsub(/^\.+|\.+$/, "", words[i])
                    if (words[i] ~ /^[0-9]+$/) consider(words[i])
                }
            }
            END { print latest + margin }
        ' "$@")
    fi
    [ "$end" -ge "$((save_frame + resume_span))" ] || end=$((save_frame + resume_span))
fi
[ "$end" -le "$last" ] || end=$last
group=long
[ "$end" -gt "$short_group_last_frame" ] || group=short
printf '%s %s\n' "$end" "$group"
