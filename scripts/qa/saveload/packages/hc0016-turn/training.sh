prepare() {
    awk -v end="$end" 'BEGIN {
        for (frame = 300; frame <= 520 && frame <= end; ++frame)
            print frame, "hc0016-turn-probe Player_1 GondorImrahil 0"
        for (frame = 580; frame <= 750 && frame <= end; ++frame)
            print frame, "hc0016-turn-probe Player_1 GondorBoromir 0"
        for (frame = 840; frame <= 1050 && frame <= end; ++frame)
            print frame, "hc0016-turn-probe Player_1 GondorKnightHorde 0"
    }'
}

check() {
    [ "$phase" = continue ] && covers 1050 || return 0
    awk -f "$package_dir/turn.awk" "$log"
}

compare() {
    covers 1050 || return 0
    for run in continue resume; do
        awk -v save="$save_frame" '$1 == "TEST" && $2 == "hc0016-turn" && $3 >= save' \
            "$out/$run.log" > "$out/hc0016-turn-$run.txt"
    done
    diff -u "$out/hc0016-turn-continue.txt" "$out/hc0016-turn-resume.txt"
}
