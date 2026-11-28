check() {
    if covers 540; then
        expect "PKG44_UPGRADE 540 UpgradeAntiCavalryDrill 1" || return 1
        expect "PKG44_UPGRADE 540 UpgradeAntiArcherDrill 0" || return 1
    fi
}
