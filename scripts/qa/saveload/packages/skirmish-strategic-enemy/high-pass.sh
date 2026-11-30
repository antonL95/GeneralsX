check() {
    if covers 100; then
        expect "TEST strategy-rows enemy frame=100 player=4 enemy=3" || return 1
        expect "TEST strategy-rows enemy frame=100 player=3 enemy=-1" || return 1
        expect "TEST strategy-rows start frame=100 player=4 start=3262.6,3366.4,8.0 base=0.0,0.0,0.0" || return 1
        expect "TEST strategy-rows start frame=100 player=3 start=827.7,544.6,8.0 base=0.0,0.0,0.0" || return 1
    fi
    if covers 600; then
        expect "TEST strategy-rows enemy frame=600 player=4 enemy=3" || return 1
    fi
    [ "$phase" = continue ] || return 0
    expect "AI_STRATEGIC_ENEMY	4	4	3	1	home=3262.6,3366.4,8.0	first=3727.1" || return 1
    [ "$(grep -c "^AI_STRATEGIC_ENEMY" "$log")" -eq 1 ] || {
        printf "Strategic enemy chosen more than once in %s\n" "$phase" >&2
        return 1
    }
}
