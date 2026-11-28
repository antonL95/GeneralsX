check() {
    if covers 200; then
        expect "TEST tree-approach topple frame=200 found=1" || return 1
    fi
    for frame in 210 300; do
        if covers "$frame"; then
            expect "TEST tree-approach fall frame=$frame toppled=1 known=1 fall=0.707,0.707" || return 1
        fi
    done
    if covers 320; then
        expect "TEST tree-approach point frame=320 moved=1 near=1" || return 1
    fi
}
