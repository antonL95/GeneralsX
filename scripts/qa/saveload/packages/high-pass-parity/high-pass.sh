prepare() {
    printf '%s snapshot-path-queue Player_1 GondorFighter 0\n' "$save_frame"
    printf '%s snapshot-path-state Player_1 GondorFighter 0\n' "$save_frame"
    frame=$((save_frame + 1))
    while [ "$frame" -le $((save_frame + 10)) ]; do
        printf '%s snapshot-path-state Player_1 GondorFighter 0\n' "$frame"
        frame=$((frame + 1))
    done
}

check() {
    expect "TEST save-load path-state frame=$save_frame waiting=1"
    awk -v first="$((save_frame + 1))" -v last="$((save_frame + 10))" '
        $1 == "TEST" && $2 == "save-load" && $3 == "path-state" {
            split($4, f, "="); split($5, w, "=")
            if (f[2] >= first && f[2] <= last && w[2] == 0) found = 1
        }
        END { exit !found }
    ' "$log" || { echo "Missing in $phase: TEST save-load path-state waiting=0 within frames $((save_frame + 1)) to $((save_frame + 10))"; return 1; }
}

compare() {
    phase=save log="$out/save.log" expect "TEST save-load path-queue frame=$save_frame queued=1"
    phase=continue log="$out/continue.log" expect "TEST save-load path-queue frame=$save_frame queued=1"
}
