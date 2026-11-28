check() {
    [ "$phase" = continue ] && covers "$save_frame" || return 0
    awk -v frame="$save_frame" '
        $1 == "TEST" && $2 == "waypoint-formation" && $4 == "PatrolGoalPathWalker" {
            if ($3 == frame) index_at_save = $5
            if ($5 > last) last = $5
        }
        END {
            if (index_at_save < 1 || index_at_save >= last) {
                print "Expected the walker partway along its waypoints at the save frame"
                exit 1
            }
        }
    ' "$log"
}

compare() {
    for phase in continue resume; do
        awk -v first="$save_frame" '$1 == "TEST" && $2 == "waypoint-formation" && $3 > first && $4 == "PatrolGoalPathWalker"' \
            "$out/$phase.log" > "$out/patrol-goal-path-$phase.txt"
    done
    [ -s "$out/patrol-goal-path-resume.txt" ] || { echo "No walker samples after the save frame"; return 1; }
    diff -u "$out/patrol-goal-path-continue.txt" "$out/patrol-goal-path-resume.txt"
}
