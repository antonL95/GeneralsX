check() {
    covers 321 || return 0
    expect "TEST horde-member-status 302 plain=1/1 special=1/1" &&
        expect "TEST horde-member-status 321 plain=0/1 special=0/0"
}
