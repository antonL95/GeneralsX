recovery_line() {
    grep -E "^TEST fear recovery frame=$1 unit=$2 " "$log" | head -n 1
}

field() {
    sed -E "s/.* $1=([0-9.]+).*/\1/"
}

prepare() {
    awk -v end="$end" 'BEGIN {
        for (frame = 233; frame <= 325 && frame <= end; ++frame) {
            print frame, "fear-recovery-state Player_1 FearRecoveryUnit 0"
            print frame, "fear-recovery-state Player_1 FearRecoveryUnit 1"
            print frame, "fear-recovery-state Player_1 FearRecoveryUnit 3"
            print frame, "fear-recovery-state Player_1 FearRecoveryUnit 4"
            print frame, "fear-recovery-state Player_1 FearRecoveryCower 0"
            print frame, "fear-recovery-state Player_1 FearRecoveryCower 1"
            print frame, "fear-recovery-state Player_1 FearRecoveryIdle 0"
            print frame, "fear-recovery-state Player_1 FearRecoveryDoomed 0"
        }
    }'
}

held() {
    covers "$1" || return 0
    recovery_line "$1" "FearRecovery$2" | grep -E " $3( |$)" > /dev/null && return 0
    printf 'fear-recovery frame %s %s: expected %s, got: %s\n' "$1" "$2" "$3" "$(recovery_line "$1" "FearRecovery$2")" >&2
    return 1
}

at() {
    held "$1" "Unit:$2" "$3"
}

flag() {
    covers "$1" || return 0
    expect "TEST fear flag frame=$1 unit=FearRecoveryUnit:$2 quick=$3 ok=1 afraid=1 state=55 temp=999999 set=4 goalcell=-1"
}

check() {
    flag 232 0 0 || return 1
    flag 232 1 1 || return 1
    flag 236 2 1 || return 1
    flag 237 3 0 || return 1
    flag 237 4 0 || return 1

    at 240 2 'state=55 temp=999999 fear=0 wait=0 x=646\.350 y=1639\.466 goalx=800\.000 goaly=1700\.000 afraid=1 moving=1 set=4' || return 1
    at 256 2 'state=55 temp=999999 fear=0 wait=0 .* afraid=1 moving=1 set=4' || return 1

    at 258 0 'state=55 temp=999999 fear=0 wait=59 x=745\.718 y=1654\.963 .* afraid=1 moving=0 set=4 angle=-2\.812' || return 1
    at 259 0 'wait=58 .* afraid=1 moving=0 set=4 angle=0\.693' || return 1
    at 318 0 'state=55 temp=999999 fear=0 wait=0 .* afraid=1 moving=0 set=4 angle=0\.693' || return 1
    at 319 0 'state=0 temp=999999 fear=0 wait=0 .* afraid=0 moving=0' || return 1

    at 258 1 'state=55 temp=999999 fear=0 wait=14 x=745\.718 y=1745\.037 .* afraid=1 moving=0 set=4 angle=2\.812' || return 1
    at 259 1 'wait=13 .* angle=-0\.693' || return 1
    at 273 1 'state=55 temp=999999 fear=0 wait=0 .* afraid=1' || return 1
    at 274 1 'state=0 temp=999999 fear=0 wait=0 .* afraid=0 moving=0' || return 1

    at 265 3 'state=55 temp=999999 fear=0 wait=59 x=585\.363 y=1785\.661 .* afraid=1 moving=0 set=4 angle=-2\.521' || return 1
    at 270 3 'state=55 temp=999999 fear=0 wait=54 .* afraid=1 moving=0 set=4 angle=-0\.103' || return 1
    at 271 3 'state=0 temp=999999 fear=0 wait=0 .* afraid=0' || return 1

    at 271 4 'state=55 temp=999999 fear=0 wait=47 x=874\.738 y=1754\.656 .* afraid=1 moving=0 set=4 angle=-2\.510' || return 1
    at 272 4 'state=1 temp=999999 fear=0 wait=0 .* goalx=920\.000 goaly=1760\.000 afraid=0' || return 1
    at 314 4 'state=0 temp=999999 fear=0 wait=0 x=924\.804 y=1764\.832 .* afraid=0 moving=0' || return 1

    at 330 2 'state=0 temp=999999 fear=0 wait=0 x=625\.545 y=1634\.687 .* afraid=0 moving=0' || return 1

    held 248 Cower:1 'temp=41 .* afraid=1 .* angle=0\.000' || return 1
    held 269 Cower:1 'temp=41 .* afraid=1 .* angle=0\.000' || return 1
    held 270 Cower:1 'temp=41 .* afraid=1 .* angle=-2\.179' || return 1
    held 299 Cower:1 'temp=41 .* afraid=1' || return 1
    held 300 Cower:1 'temp=999999 .* afraid=0' || return 1
    held 240 Idle:0 'state=1 temp=41 .* x=906\.414 y=1880\.194 .* afraid=1 moving=0' || return 1
    held 299 Idle:0 'state=1 temp=41 .* x=906\.414 y=1880\.194 .* afraid=1 moving=0' || return 1
    held 300 Idle:0 'state=1 temp=999999 .* goalx=1060\.000 goaly=1880\.000 afraid=0 moving=1' || return 1
    held 250 Doomed:0 'state=0 temp=41 .* afraid=1' || return 1
    held 251 Doomed:0 'state=13 temp=999999 fear=0 .* afraid=0' || return 1
    held 250 Shaken:0 'state=1 temp=41 .* afraid=1 moving=0' || return 1
    held 330 Shaken:0 'state=1 temp=999999 .* goalx=700\.000 goaly=1890\.000 afraid=0 moving=1' || return 1
    if covers 248; then
        expect 'TEST fear lock frame=248 unit=FearRecoveryIdle:0 held=1 before=41 after=41 afraid=1' || return 1
    fi

    if covers 240; then
        expect 'TEST fear lock frame=240 unit=FearRecoveryCower:0 held=1 before=41 after=41 afraid=1' || return 1
    fi
    if covers 250; then
        expect 'TEST fear lock frame=250 unit=FearRecoveryCower:0 held=1 before=41 after=41 afraid=1' || return 1
        grep -E '^TEST fear recovery frame=250 unit=FearRecoveryHorde:0 state=0 temp=39 fear=20 wait=0 ' "$log" || return 1
    fi
    if covers 262; then
        grep -E '^TEST fear recovery frame=262 unit=FearRecoveryHorde:0 state=0 temp=39 ' "$log" || return 1
    fi
    if covers 250 && covers 262; then
        before=$(recovery_line 250 FearRecoveryHorde:0 | field x)
        after=$(recovery_line 262 FearRecoveryHorde:0 | field x)
        printf 'fear-recovery horde x %s -> %s\n' "$before" "$after"
        awk -v a="$before" -v b="$after" 'BEGIN { exit !(b < a - 5) }' || return 1
    fi
    if covers 276; then
        expect 'TEST fear lock frame=276 unit=FearRecoveryCower:0 held=0 before=41 after=999999 afraid=0' || return 1
    fi
}
