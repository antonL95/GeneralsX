check() {
    if covers 670; then
        expect "PKG44_UPGRADE 670 UpgradeAntiCavalryDrill 1" || return 1
        expect "PKG44_UPGRADE 670 UpgradeAntiArcherDrill 0" || return 1
    fi
}
