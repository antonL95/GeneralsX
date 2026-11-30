#!/bin/sh
set -eu

limit=$1
shift
while [ "$1" != -- ]; do
    if [ -f "$1" ]; then
        while IFS= read -r setting || [ -n "$setting" ]; do
            case "$setting" in
                '') ;;
                *+=*)
                    name=${setting%%+=*}
                    eval "current=\${$name-}"
                    export "$name=${current:+$current;}${setting#*+=}"
                    ;;
                *) export "$setting" ;;
            esac
        done < "$1"
    fi
    shift
done
shift

if [ "${SAVE_LOAD_GDB:-}" = 1 ]; then
    set -- gdb -q -nx -batch -return-child-result -ex 'set debuginfod enabled off' \
        -ex 'set print thread-events off' ${SAVE_LOAD_GDB_SCRIPT:+-x "$SAVE_LOAD_GDB_SCRIPT"} \
        -ex run -ex 'python if gdb.selected_thread(): gdb.execute("backtrace")' --args "$@"
elif setarch "$(uname -m)" -R true 2> /dev/null; then
    set -- setarch "$(uname -m)" -R "$@"
fi
if [ "${SAVE_LOAD_KEEP_HOME:-}" != 1 ]; then
    set -- env -u HOME "$@"
fi

started=$(date +%s)
status=0
timeout --signal=INT --kill-after=10 "$limit" "$@" || status=$?
if { [ "$status" = 124 ] || [ "$status" = 137 ]; } && [ "$(($(date +%s) - started))" -ge "$limit" ]; then
    printf 'Phase timeout: %s killed after %ss\n' "${SAVE_LOAD_PHASE:-engine}" "$limit"
fi
exit "$status"
