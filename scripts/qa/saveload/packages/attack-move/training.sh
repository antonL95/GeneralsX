prepare() {
    awk -v end="$end" 'BEGIN {
        for (frame = 244; frame <= 700 && frame <= end; frame++)
            print frame, "attack-move-probe Player_1 AttackMoveHorde 0 PlyrCreeps:AttackMoveHordeMid:0,PlyrCreeps:AttackMoveHordeEnd:0"
    }'
}

check() {
    if covers 203; then
        expect "TEST attack-move-hotkey frame=203 key=A attack-move=1 needs-target=1"
    fi
    if ! covers 960; then
        return 0
    fi
    awk '
        $1 == "TEST" && $2 == "attack-move" {
            who = substr($3, 5)
            split($4, f, "=")
            split($5, px, "=")
            split($9, goal, "=")
            split($10, mid, "=")
            split($11, e, "=")
            x[who, f[2]] = px[2]
            midHealth[who, f[2]] = mid[2]
            endHealth[who, f[2]] = e[2]
            if (who == "AttackMoveHorde" && f[2] + 0 >= 244 && f[2] + 0 <= 700) {
                if (mid[2] + 0 >= 0 && mid[2] + 0 < 100) baitEngaged = 1
                if (baitEngaged && mid[2] == -1) baitCleared = 1
                if (baitEngaged && !baitCleared && goal[2] == 1650) resumedEarly = 1
                if (baitCleared && goal[2] == 1650) resumed = 1
                if (resumed && e[2] + 0 >= 0 && e[2] + 0 < 100) endpointEngaged = 1
            }
        }
        END {
            bad = 0
            if (midHealth["AttackMoveUnit", 330] != -1 || endHealth["AttackMoveUnit", 330] != 100) bad = 1
            if (endHealth["AttackMoveUnit", 700] != -1) bad = 1
            if (!baitEngaged || !baitCleared || resumedEarly || !resumed || !endpointEngaged ||
                endHealth["AttackMoveHorde", 700] != -1 || x["AttackMoveHorde", 700] < 1600) bad = 1
            if (midHealth["AttackMoveUnit", 800] != 100 || x["AttackMoveUnit", 800] < 3180) bad = 1
            if (midHealth["AttackMoveHorde", 960] != 100 || x["AttackMoveHorde", 960] < 1600) bad = 1
            if (midHealth["AttackMoveUnit", 960] != 100) bad = 1
            exit bad
        }
    ' "$log" || {
        printf 'attack-move: attack move did not engage on the way and at the destination, or a plain move did\n' >&2
        return 1
    }
}
