check() {
    if covers 242; then
        expect 'TEST castle-member-eva eva frame=242 event=CastleMemberEvaFirstHit played=1'
    fi
    if covers 253; then
        expect 'TEST castle-member-eva eva frame=253 event=CastleMemberEvaFarHit played=0'
    fi
    if covers 258; then
        expect 'TEST castle-member-eva eva frame=258 event=CastleMemberEvaFarHit played=1'
    fi
    if covers 245; then
        expect 'TEST castle-member-eva eva frame=245 event=GenericEnemyUnitSighted played=1'
    fi
    if covers 256; then
        if ! grep -Eq 'AUDIO TRACE frame=251 kind=sound-queue owner=[0-9]+ handle=[0-9]+ event=CastleMemberEvaBuildLoop' "$log"; then
            printf 'Missing CastleMemberEvaBuildLoop sound-queue trace in %s\n' "$phase" >&2
            return 1
        fi
        if ! grep -Eq 'AUDIO TRACE frame=252 kind=start owner=[0-9]+ handle=[0-9]+ event=CastleMemberEvaBuildLoop detail=attack' "$log"; then
            printf 'Missing CastleMemberEvaBuildLoop start trace in %s\n' "$phase" >&2
            return 1
        fi
        if ! grep -Eq 'AUDIO TRACE frame=256 kind=segment owner=[0-9]+ handle=[0-9]+ event=CastleMemberEvaBuildLoop detail=decay' "$log"; then
            printf 'Missing CastleMemberEvaBuildLoop decay stop trace in %s\n' "$phase" >&2
            return 1
        fi
    fi
    if covers 264; then
        expect 'TEST castle-member-eva eva frame=264 event=CastleMemberEvaKeepAttack played=1'
    fi
    if covers 274; then
        expect 'TEST castle-member-eva since frame=274 event=CastleBreached since=270 played=0'
    fi
    if covers 284; then
        expect 'TEST castle-member-eva since frame=284 event=CastleBreached since=280 played=1'
    fi
    if covers 305; then
        expect 'TEST castle-member-eva since frame=305 event=CampDestroyed since=295 played=1'
    fi
    if covers 321; then
        expect 'TEST castle-member-eva since frame=321 event=EnemyCampDestroyed since=318 played=0'
    fi
    if covers 345; then
        expect 'TEST castle-member-eva since frame=345 event=EnemyCampDestroyed since=323 played=1'
    fi
    if covers 365; then
        expect 'TEST castle-member-eva since frame=365 event=CastleMemberEvaQuietHit since=355 played=1'
    fi
    if covers 430; then
        expect 'TEST castle-member-eva since frame=430 event=CastleMemberEvaQuietHit since=395 played=0'
    fi
    if covers 475; then
        expect 'TEST castle-member-eva since frame=475 event=CastleMemberEvaQuietHit since=465 played=1'
    fi
}
