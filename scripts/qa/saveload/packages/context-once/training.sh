check() {
    if covers 315; then
        expect 'TEST context-once frame=310 unit=ContextOnceMover result=MSG_DO_MOVETO commands=1 hints=1 sent=MSG_DO_MOVETO'
        expect 'TEST context-once frame=311 unit=ContextOnceAttacker result=MSG_DO_ATTACK_OBJECT commands=1 hints=1 sent=MSG_DO_ATTACK_OBJECT'
        expect 'TEST context-once frame=312 unit=ContextOnceCapturer result=MSG_DO_SPECIAL_POWER_AT_OBJECT commands=1 hints=1 sent=MSG_DO_SPECIAL_POWER_AT_OBJECT'
        expect 'TEST context-once frame=313 unit=ContextOnceRider result=MSG_ENTER commands=1 hints=1 sent=MSG_ENTER'
        expect 'TEST context-once frame=314 unit=ContextOncePorter result=MSG_DO_SPECIAL_POWER_AT_OBJECT commands=1 hints=1 sent=MSG_DO_SPECIAL_POWER_AT_OBJECT'
        expect 'TEST context-once frame=315 unit=ContextOnceTreeGrabber result=MSG_DO_SPECIAL_POWER_AT_OBJECT commands=1 hints=1 sent=MSG_DO_SPECIAL_POWER_AT_OBJECT'
    fi
}
