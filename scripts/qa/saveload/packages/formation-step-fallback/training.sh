check() {
    if covers 243; then
        expect 'TEST formation-fallback 243 pending=1 fallback=0 route=0 idle=1 x=1552.000 y=902.000' || return 1
    fi
    for frame in 244 245; do
        if covers "$frame"; then
            expect "TEST formation-fallback $frame pending=0 fallback=1 route=0 idle=1 x=1552.000 y=902.000" || return 1
        fi
    done
}
