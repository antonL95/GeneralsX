check() {
    if covers 200; then
        expect "TEST tree-approach topple frame=200 found=1 tree=1404,2748" || return 1
    fi
    for frame in 230 320; do
        if covers "$frame"; then
            expect "TEST tree-approach candidate frame=$frame wall=1 adjusted=1 accepted=0" || return 1
        fi
    done
    for frame in 231 321; do
        if covers "$frame"; then
            expect "TEST tree-approach candidate frame=$frame wall=0 adjusted=1 accepted=1" || return 1
        fi
    done
    if covers 330; then
        expect "TEST tree-approach wallpoint frame=330 moved=1 rejected=0 onwall=0" || return 1
    fi
    if covers 335; then
        expect "TEST tree-approach point frame=335 moved=1 near=1 rejected=0 onwall=0" || return 1
    fi
}
