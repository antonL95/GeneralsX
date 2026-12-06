check() {
    for frame in 242 245; do
        covers "$frame" || continue
        expect "TEST script-deselect-condition frame=$frame before=1 after=0 uiHiddenMid=0" || return 1
    done
}
