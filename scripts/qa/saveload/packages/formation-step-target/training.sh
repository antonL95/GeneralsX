check() {
    covers 245 || return 0
    result=0
    expect 'TEST formation-step 245 cliff-same start=155,90,2 step=155,90,2 slot=155,90,2 layer=1,1,1,1 allowed=1' || result=1
    expect 'TEST formation-step 245 cliff-clear start=155,90,2 step=153,90,0 slot=152,90,0 layer=1,1,1,1 allowed=1' || result=1
    expect 'TEST formation-step 245 clear-clear start=152,90,0 step=153,90,0 slot=152,92,0 layer=1,1,1,1 allowed=1' || result=1
    expect 'TEST formation-step 245 clear-cliff start=152,90,0 step=155,90,2 slot=153,90,0 layer=1,1,1,1 allowed=0' || result=1
    expect 'TEST formation-step 245 clear-step-cliff-slot start=152,90,0 step=153,90,0 slot=155,90,2 layer=1,1,1,1 allowed=1' || result=1
    expect 'TEST formation-step 245 cliff-step-clear-slot start=155,90,2 step=155,90,2 slot=153,90,0 layer=1,1,1,1 allowed=0' || result=1
    return "$result"
}
