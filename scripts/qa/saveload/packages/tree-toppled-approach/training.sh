check() {
    if covers 200; then
        expect "TEST tree-approach topple frame=200 found=1 tree=2878,2979" || return 1
    fi
    for frame in 210 300; do
        if covers "$frame"; then
            expect "TEST tree-approach fall frame=$frame toppled=1 known=1 fall=10.000,10.000" || return 1
        fi
    done
    if covers 320; then
        expect "TEST tree-approach point frame=320 moved=1 near=1 rejected=0 onwall=0" || return 1
    fi
}
