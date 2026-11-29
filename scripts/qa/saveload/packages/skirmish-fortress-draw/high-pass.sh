check() {
    grep -q " create Player_2 FortressDrawRichHall " "$out/continue.txt" || return 0
    [ "$phase" = continue ] || return 0
    if covers 364; then
        expect "AI_FORTRESS_DRAW	364	4	FortressDrawRichHall	FortressDrawRichDrill	5" || return 1
    fi
    if covers 424; then
        expect "AI_FORTRESS_DRAW	424	4	FortressDrawPoorHall	FortressDrawPoorDrill	10" || return 1
    fi
}
