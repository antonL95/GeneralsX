check() {
    if covers 745; then
        expect 'TEST context-once frame=740 unit=ContextOnceMover result=MSG_DO_MOVETO commands=1 hints=1 sent=MSG_DO_MOVETO'
        expect 'TEST context-once frame=741 unit=ContextOnceAttacker result=MSG_DO_ATTACK_OBJECT commands=1 hints=1 sent=MSG_DO_ATTACK_OBJECT'
        expect 'TEST context-once frame=742 unit=ContextOnceCapturer result=MSG_DO_SPECIAL_POWER_AT_OBJECT commands=1 hints=1 sent=MSG_DO_SPECIAL_POWER_AT_OBJECT'
        expect 'TEST context-once frame=743 unit=ContextOnceRider result=MSG_ENTER commands=1 hints=1 sent=MSG_ENTER'
        expect 'TEST context-once frame=744 unit=ContextOncePorter result=MSG_DO_SPECIAL_POWER_AT_OBJECT commands=1 hints=1 sent=MSG_DO_SPECIAL_POWER_AT_OBJECT'
        expect 'TEST context-once frame=745 unit=ContextOnceTreeGrabber result=MSG_DO_SPECIAL_POWER_AT_OBJECT commands=1 hints=1 sent=MSG_DO_SPECIAL_POWER_AT_OBJECT'
    fi
}
