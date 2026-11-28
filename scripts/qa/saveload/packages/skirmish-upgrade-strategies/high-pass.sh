check() {
    if covers 540; then
        expect "PKG44_UPGRADE 540 UpgradeStrategyUnlock 1" || return 1
        expect "PKG44_UPGRADE 540 UpgradeStrategyOil 1" || return 1
        expect "PKG44_UPGRADE 540 UpgradeStrategyFortress 0" || return 1
    fi
    if covers 595; then
        expect "PKG44_UPGRADE 595 UpgradeStrategyFortress 0" || return 1
    fi
}
