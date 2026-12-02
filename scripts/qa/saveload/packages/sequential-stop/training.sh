check() {
    if covers 252; then
        expect 'TEST sequential-stop frame=252 count=2'
    fi
    if covers 258; then
        expect 'TEST sequential-stop frame=258 count=4'
    fi
}
