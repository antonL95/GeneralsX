check() {
    if covers 130; then
        expect "BUTTON-IMAGE frame=130 name=Command_PurchaseUpgradeArnorBasicTrainingForElves found=1 image=UIRivendellBCnew" || return
    fi
}
