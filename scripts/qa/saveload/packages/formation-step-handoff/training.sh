check() {
    covers 244 && covers 260 || return 0
    expect 'TEST formation-handoff 244 pending=1 idle=1 physics-frame=244 x=1552.000 y=902.000' || return 1
    grep -Eq '^TEST formation-handoff 245 pending=0 idle=1 physics-frame=[0-9]+ x=1552\.000 y=902\.000$' "$log" || return 1
    expect 'TEST formation-handoff 249 pending=0 idle=1 physics-frame=249 x=1552.000 y=902.000' || return 1
    expect 'TEST formation-handoff 250 pending=0 idle=1 physics-frame=250 x=1552.000 y=902.000' || return 1
    expect 'TEST formation-handoff 254 pending=1 idle=1 physics-frame=254 x=1552.000 y=902.000' || return 1
    expect 'TEST formation-handoff 259 pending=0 idle=1 physics-frame=259 x=1532.000 y=902.000' || return 1
    awk '
        $1 == "TEST" && $2 == "formation-handoff" && $4 == "pending=0" && $5 == "idle=1" {
            x = substr($7, 3) + 0
            if ($3 == 255 && x > 1552 && x < 1554) marked++
            if ($3 == 260 && x > 1532 && x < 1534) ordinary++
        }
        END { exit !(marked == 1 && ordinary == 1) }
    ' "$log"
}
