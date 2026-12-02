check() {
    if covers 232; then
        test "$(grep -c '^TEST controlbar-override frame=23[012] .* set=1 stored=1 ' "$log")" -eq 6 || {
            printf 'controlbar-override-order: an override was not stored\n' >&2
            return 1
        }
    fi
}

same_save() {
    test "$(wc -c < "$1")" -eq "$(wc -c < "$2")" &&
        test -z "$(cmp -l "$1" "$2" | awk '$1 < 27 || $1 > 42')"
}

compare() {
    first=$(find "$out/data" -name order-first.sav | head -1)
    second=$(find "$out/data" -name order-second.sav | head -1)
    parity=$(find "$out/data" -name parity.sav | head -1)
    resaved=$(find "$out/data" -name order-resaved.sav | head -1)
    same_save "$first" "$second" || {
        printf 'controlbar-override-order: two saves of one state differ\n' >&2
        return 1
    }
    same_save "$parity" "$resaved" || {
        printf 'controlbar-override-order: a loaded save written again differs\n' >&2
        return 1
    }
}
