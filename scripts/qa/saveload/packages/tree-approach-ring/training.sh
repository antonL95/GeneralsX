check() {
    for frame in 230 320; do
        if covers "$frame"; then
            expect "TEST tree-approach-ring frame=$frame accepted=1 cell-offset=0,1" || return 1
        fi
    done
}
