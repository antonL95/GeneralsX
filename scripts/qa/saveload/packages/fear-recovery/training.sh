recovery_line() {
    grep -E "^TEST fear recovery frame=$1 unit=$2 " "$log" | head -n 1
}

check() {
    if covers 232; then
        grep -E '^TEST fear flag frame=232 unit=FearRecoveryUnit:0 quick=0 ok=1 afraid=1 fear=([6-9][0-9]|1[01][0-9]|120) temp=1$' "$log" || return 1
        expect 'TEST fear flag frame=232 unit=FearRecoveryUnit:1 quick=1 ok=1 afraid=1 fear=15 temp=1' || return 1
    fi
    if covers 236; then
        expect 'TEST fear flag frame=236 unit=FearRecoveryUnit:2 quick=1 ok=1 afraid=1 fear=15 temp=1' || return 1
    fi
    if covers 240; then
        grep -E '^TEST fear recovery frame=240 unit=FearRecoveryUnit:2 state=1 temp=1 fear=11 ' "$log" || return 1
    fi
    if covers 250; then
        grep -E '^TEST fear recovery frame=250 unit=FearRecoveryUnit:0 state=0 temp=(1|999999) fear=([4-9][0-9]|10[0-9]) ' "$log" || return 1
        grep -E '^TEST fear recovery frame=250 unit=FearRecoveryUnit:1 state=0 temp=999999 fear=0 ' "$log" || return 1
    fi
    if covers 256; then
        grep -E '^TEST fear recovery frame=256 unit=FearRecoveryUnit:2 state=1 temp=999999 fear=0 .* goalx=960\.000 goaly=1640\.000$' "$log" || return 1
    fi
    if covers 256 && covers 330; then
        before=$(recovery_line 256 FearRecoveryUnit:2 | sed -E 's/.* x=([0-9.]+) .*/\1/')
        after=$(recovery_line 330 FearRecoveryUnit:2 | sed -E 's/.* x=([0-9.]+) .*/\1/')
        printf 'fear-recovery resumed x %s -> %s\n' "$before" "$after"
        awk -v a="$before" -v b="$after" 'BEGIN { exit !(b > a + 50) }' || return 1
        grep -E '^TEST fear recovery frame=330 unit=FearRecoveryUnit:2 .* goalx=960\.000 goaly=1640\.000$' "$log" || return 1
    fi
    if covers 330; then
        grep -E '^TEST fear recovery frame=330 unit=FearRecoveryUnit:0 state=0 temp=999999 fear=0 ' "$log" || return 1
    fi
}
