check() {
    if covers 252; then
        expect 'TEST idle-worker-destroy frame=252 added=1'
    fi
    if covers 256; then
        expect 'TEST idle-worker-destroy probe frame=256 listed=0'
    fi
}
