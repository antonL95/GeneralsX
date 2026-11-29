check() {
    [ "$phase" = continue ] || return 0
    if covers 124; then
        expect "AI_ANTI_SCORE	124	4	AntiRushCavalryUnit	AntiRushCavalryDrill	2" || return 1
        expect "AI_ANTI_SCORE	124	4	AntiRushArcherUnit	AntiRushArcherDrill	3" || return 1
    fi
}
