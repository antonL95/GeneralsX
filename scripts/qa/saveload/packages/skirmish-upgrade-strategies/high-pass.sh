check() {
    if covers 540; then
        expect "PKG44_UPGRADE 540 UpgradeStrategyUnlock 1" || return 1
    fi
    if covers 600; then
        expect "PKG44_UPGRADE 600 UpgradeStrategyOil 1" || return 1
    fi
}
