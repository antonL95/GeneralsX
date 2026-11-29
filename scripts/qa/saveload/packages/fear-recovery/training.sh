recovery_line() {
    grep -E "^TEST fear recovery frame=$1 unit=$2 " "$log" | head -n 1
}

field() {
    sed -E "s/.* $1=([0-9.]+).*/\1/"
}

check() {
    if covers 232; then
        grep -E '^TEST fear flag frame=232 unit=FearRecoveryUnit:0 quick=0 ok=1 afraid=1 fear=[0-9]+ temp=1$' "$log" || return 1
        expect 'TEST fear flag frame=232 unit=FearRecoveryUnit:1 quick=1 ok=1 afraid=1 fear=1815 temp=1' || return 1
    fi
    if covers 236; then
        expect 'TEST fear flag frame=236 unit=FearRecoveryUnit:2 quick=1 ok=1 afraid=1 fear=1815 temp=1' || return 1
    fi
    if covers 240; then
        grep -E '^TEST fear recovery frame=240 unit=FearRecoveryUnit:2 state=1 temp=1 fear=1811 wait=15 ' "$log" || return 1
        expect 'TEST fear lock frame=240 unit=FearRecoveryCower:0 held=1 before=41 after=41 afraid=1' || return 1
    fi
    if covers 250; then
        wait=$(recovery_line 250 FearRecoveryUnit:0 | grep -E ' state=0 temp=1 ' | field wait)
        printf 'fear-recovery slow wait %s\n' "$wait"
        awk -v w="$wait" 'BEGIN { exit !(w >= 60 && w <= 120) }' || return 1
        grep -E '^TEST fear recovery frame=250 unit=FearRecoveryUnit:1 state=0 temp=1 fear=1797 wait=15 ' "$log" || return 1
        expect 'TEST fear lock frame=250 unit=FearRecoveryCower:0 held=1 before=41 after=41 afraid=1' || return 1
        grep -E '^TEST fear recovery frame=250 unit=FearRecoveryHorde:0 state=0 temp=39 fear=20 wait=0 ' "$log" || return 1
    fi
    if covers 256; then
        grep -E '^TEST fear recovery frame=256 unit=FearRecoveryUnit:1 state=0 temp=1 fear=1791 wait=15 ' "$log" || return 1
        grep -E '^TEST fear recovery frame=256 unit=FearRecoveryUnit:2 state=1 temp=1 fear=1795 wait=15 ' "$log" || return 1
    fi
    if covers 262; then
        grep -E '^TEST fear recovery frame=262 unit=FearRecoveryUnit:1 state=0 temp=41 fear=14 wait=0 ' "$log" || return 1
        grep -E '^TEST fear recovery frame=262 unit=FearRecoveryHorde:0 state=0 temp=39 ' "$log" || return 1
    fi
    if covers 274; then
        grep -E '^TEST fear recovery frame=274 unit=FearRecoveryUnit:1 state=0 temp=41 fear=2 wait=0 ' "$log" || return 1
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
    if covers 280; then
        grep -E '^TEST fear recovery frame=280 unit=FearRecoveryUnit:1 state=0 temp=999999 fear=0 wait=0 ' "$log" || return 1
    fi
    if covers 256 && covers 330; then
        before=$(recovery_line 256 FearRecoveryUnit:2 | field x)
        after=$(recovery_line 330 FearRecoveryUnit:2 | field x)
        printf 'fear-recovery resumed x %s -> %s\n' "$before" "$after"
        awk -v a="$before" -v b="$after" 'BEGIN { exit !(b > a + 25) }' || return 1
        grep -E '^TEST fear recovery frame=330 unit=FearRecoveryUnit:2 state=1 temp=999999 fear=0 .* goalx=960\.000 goaly=1640\.000$' "$log" || return 1
    fi
    if covers 300; then
        grep -E '^TEST fear recovery frame=300 unit=FearRecoveryUnit:0 state=0 temp=41 fear=[0-9]+ wait=0 ' "$log" || return 1
    fi
}
