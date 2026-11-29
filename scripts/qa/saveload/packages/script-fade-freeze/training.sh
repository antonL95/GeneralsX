check() {
    result=0
    if covers 270; then
        expect "TEST script audio freeze frame=270 stage=before update=0 fade=1.000" || result=1
    fi
    if covers 271; then
        expect "TEST script audio freeze frame=271 stage=frozen update=1 fade=0.967" || result=1
        expect "TEST script audio freeze frame=271 stage=frozen update=10 fade=0.667" || result=1
    fi
    if covers 272; then
        expect "TEST script audio freeze frame=272 stage=after update=10 fade=0.600" || result=1
    fi
    return "$result"
}
