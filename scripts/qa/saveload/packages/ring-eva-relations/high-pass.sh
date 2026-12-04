active() {
    grep -q '^250 ringchain-gollum Player_2 RingEvaGollum 0$' "$out/commands.txt"
}

relation() {
    case "${RING_EVA_CASE:-enemy}" in
        ally) setup=hud-tribute-ally; allied=1; enemy=0 ;;
        enemy) setup=hud-tribute-setup; allied=0; enemy=1 ;;
        *) printf 'Unknown Ring EVA case %s\n' "$RING_EVA_CASE" >&2; return 1 ;;
    esac
}

prepare() {
    active || return 0
    relation || return 1
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=1' 'GENERALSX_TEST_SETUP+=slot1.state=player' \
        'GENERALSX_TEST_SETUP+=slot1.ip=1' 'GENERALSX_TEST_SETUP+=slot1.faction=FactionMen' \
        'GENERALSX_TEST_NO_VICTORY=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_TEST_NO_VICTORY=1' >> "$out/resume.env"
    printf '%s\n' "245 $setup Player_1 Player_2 0"
}

check() {
    active || return 0
    relation || return 1
    expect 'TEST ringchain frame=285 rings=1 holder=- upgrade=0 fortress-upgrade=0 fortress-flag=0 recruitable=0 hero=0' &&
    expect 'TEST ringchain frame=460 rings=1 holder=RingEvaCarrier upgrade=0 fortress-upgrade=0 fortress-flag=0 recruitable=0 hero=0' &&
    expect "TEST ringchain-eva frame=460 event=RingPickedUpEnemy played=$enemy" &&
    expect 'TEST ringchain frame=1100 rings=0 holder=- upgrade=1 fortress-upgrade=1 fortress-flag=1 recruitable=1 hero=0' &&
    expect "TEST ringchain-eva frame=1100 event=AlliedPlayerGainsRing played=$allied" &&
    expect "TEST ringchain-eva frame=1100 event=EnemyPlayerGainsRing played=$enemy" &&
    expect 'TEST ringchain-eva frame=1100 event=LocalPlayerGainsRing played=0'
}
