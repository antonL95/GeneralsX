prepare() {
    grep -Fq ' team-production-build-pair ' "$out/commands.txt" || return 0
    printf '%s pkg67-load-levels - - 0 %s/levels.ini\n' 45 "$package_dir" "$save_frame" "$package_dir"
}

check() {
    grep -Fq ' team-production-build-pair ' "$out/commands.txt" || return 0
    if covers 156; then
        expect 'TEST team-production-open frame=156 open=1 members=0' || return 1
        expect 'TEST team-production frame=156 onCreate=0 rank=1 threatRank=3 upgrade=0 members=0 pending=0 ready=0 upgraded=0' || return 1
    fi
    if covers 205; then
        expect 'TEST team-production-open frame=205 open=1 members=2' || return 1
        expect 'TEST team-production frame=205 onCreate=0 rank=1 threatRank=3 upgrade=0 members=2 pending=1 ready=1 upgraded=0' || return 1
    fi
}
