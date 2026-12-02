check() {
    if covers 243; then
        expect 'TEST script-save load frame=243 emptied=0 count=1'
    fi
    if covers 244; then
        expect 'TEST script-save unload frame=244 emptied=1 count=0'
    fi
    if covers 248; then
        expect 'TEST script-save music frame=248 same=1'
    fi
}
