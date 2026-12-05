check() {
    covers 244 && covers 250 || return 0
    expect 'TEST formation-handoff 244 pending=1 idle=1 physics-frame=244 x=1552.000 y=902.000' || return 1
    grep -Eq '^TEST formation-handoff 245 pending=0 idle=1 physics-frame=[0-9]+ x=1552\.000 y=902\.000$' "$log" || return 1
    expect 'TEST formation-handoff 249 pending=0 idle=1 physics-frame=249 x=1552.000 y=902.000' || return 1
    grep -Eq '^TEST formation-handoff 250 pending=0 idle=1 physics-frame=[0-9]+ x=1553\.000 y=902\.000$' "$log"
}
