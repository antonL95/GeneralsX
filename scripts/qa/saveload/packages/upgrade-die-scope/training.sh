check() {
    grep -q ' objupgrade Player_1 UpgradeDieScopeProducer 0 UpgradeDieScopeSpawn$' "$out/commands.txt" || return 0
    if covers 220; then
        expect 'PKG68 spawn frame=220 producer=UpgradeDieScopeProducer index=0 unit=UpgradeDieScopeUnit found=1' || return 1
        expect 'PKG68 spawn frame=220 producer=UpgradeDieScopeProducer index=1 unit=UpgradeDieScopeUnit found=1' || return 1
    fi
    if covers 245; then
        [ "$(grep -c '^TEST list 245 Player_1 UpgradeDieScopeProducer ' "$log")" -eq 1 ] || return 1
    fi
    if covers 246; then
        expect 'TEST hero-unlock-upgrade frame=246 upgrade=UpgradeDieScopePlayer complete=1' || return 1
    fi
    if covers 249; then
        expect 'TEST hero-unlock-upgrade frame=249 upgrade=UpgradeDieScopePlayer complete=0' || return 1
    fi
    if covers 252; then
        grep -E '^TEST hero-ability-probe frame=252 tag=transferred template=UpgradeDieScopeUnit alive=1 .* team=PlyrCivilian ' "$log" || return 1
        expect 'TEST check-upgrade frame=252 found=1' || return 1
    fi
    if covers 262; then
        expect 'TEST hero-unlock-upgrade frame=253 upgrade=UpgradeDieScopePlayer complete=1' || return 1
        expect 'TEST hero-unlock-upgrade frame=260 upgrade=UpgradeDieScopePlayer complete=0' || return 1
        expect 'TEST hero-unlock-upgrade frame=261 upgrade=UpgradeDieScopePlayer complete=1' || return 1
        expect 'TEST check-upgrade frame=262 found=0' || return 1
    fi
}
