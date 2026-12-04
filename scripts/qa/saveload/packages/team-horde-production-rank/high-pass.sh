prepare() {
    grep -Fq ' team-production-build ' "$out/commands.txt" || return 0
    printf '%s pkg67-load-levels - - 0 %s/levels.ini\n' 45 "$package_dir" "$save_frame" "$package_dir"
    if [ -f "$package_dir/cap-seven.ini" ]; then
        printf '%s pkg67-load-levels - - 0 %s/cap-seven.ini\n' 45 "$package_dir" "$save_frame" "$package_dir"
    fi
}

check() {
    grep -Fq ' xpstate PlyrCreeps TeamProductionVeteran ' "$out/commands.txt" || return 0
    max=6
    if [ -f "$package_dir/cap-seven.ini" ]; then
        max=7
    fi
    if covers 176; then
        expect 'TEST team-production frame=176 onCreate=0 rank=1 threatRank=3 upgrade=0 members=1 pending=1 ready=0 upgraded=0' || return 1
        grep -E "^TEST xp-state frame=176 object=[0-9]+ TeamProductionVeteran rank=4 max=$max xp=1[.]000 progress=0[.]000 start=4$" "$log" || return 1
    fi
    if covers 180; then
        expect 'TEST team-production frame=180 onCreate=1 rank=3 threatRank=3 upgrade=1 members=1 pending=0 ready=1 upgraded=1' || return 1
        grep -E "^TEST xp-state frame=180 object=[0-9]+ TeamProductionVeteran rank=6 max=$max xp=21[.]000 progress=[0-9.]+ start=4$" "$log" || {
            grep '^TEST xp-state frame=180 .* TeamProductionVeteran ' "$log"
            printf 'Expected the veteran to gain two levels from its starting rank of four\n'
            return 1
        }
    fi
}
