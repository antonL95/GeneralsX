check() {
    result=0
    if covers 240; then
        expect "TEST script audio override set frame=240 mapped=1" || result=1
    fi
    for frame in 242 246; do
        if covers "$frame"; then
            expect "TEST script audio override frame=$frame event=AudioVolumeOverrideFixture volume=0.250" || result=1
        fi
    done
    return "$result"
}
