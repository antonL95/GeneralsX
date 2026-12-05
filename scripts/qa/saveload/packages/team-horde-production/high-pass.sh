prepare() {
    grep -Fq ' team-production-build ' "$out/commands.txt" || return 0
    printf '%s pkg67-load-levels - - 0 %s/levels.ini\n' 45 "$package_dir" "$save_frame" "$package_dir"
}

check() {
    grep -Fq ' team-production-build ' "$out/commands.txt" || return 0
    if covers 155; then
        expect 'TEST team-production frame=155 onCreate=0 rank=1 threatRank=3 upgrade=0 members=0 pending=0 ready=0 upgraded=0' || return 1
    fi
    if covers 500; then
        awk '
            /^TEST team-production frame=500 onCreate=1 rank=3 threatRank=3 upgrade=1 / {
                split($8, members, "=")
                split($11, upgraded, "=")
                if (members[2] > 0 && members[2] == upgraded[2]) passed = 1
                print
            }
            END {
                if (!passed) print "Expected one OnCreate and one production grant by frame 500"
                exit !passed
            }
        ' "$log"
    fi
}
