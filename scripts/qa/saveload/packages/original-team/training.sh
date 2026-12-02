check() {
    if covers 248; then
        expect 'TEST original-team-enter frame=248 left=1 count=1'
    fi
    if covers 252; then
        expect 'TEST original-team-leave frame=252 kept=1 count=0'
    fi
}
