captor_state() {
    if covers "$1"; then
        awk -v frame="$1" -v flag="$2" -v captor="$3" -v side="$4" '
            $0 ~ "^TEST capture captor frame=" frame " flag=" flag " " {
                print
                found = $0 ~ " captor=" captor " "
                next
            }
            found == 1 && /^Lua: capture side / {
                print
                ok = side == "nil" ? $4 == "nil" : $4 != "nil"
                found = 2
            }
            END { exit !ok }
        ' "$log" || return 1
    fi
}

check() {
    captor_state 240 0 GondorForlong some || return 1
    captor_state 256 0 none nil || return 1
    captor_state 300 1 GondorForlong some || return 1
    captor_state 900 1 none nil || return 1
}
