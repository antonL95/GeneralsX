alone() {
    grep -q 'create Player_1 SnowPalmAfter' "$out/commands.txt"
}

check() {
    alone || return 0
    for frame in 16 250; do
        covers "$frame" || continue
        [ "$(grep "^TEST check-upgrade frame=$frame " "$log" | tr '\n' ' ')" = "TEST check-upgrade frame=$frame found=0 TEST check-upgrade frame=$frame found=1 " ] || {
            printf 'weather-condition-events: frame %s expected SnowPalmBefore found=0 then SnowPalmAfter found=1\n' "$frame" >&2
            return 1
        }
    done
}
