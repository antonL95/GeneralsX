check() {
	if covers 241; then
		expect "TEST tc frame=240 action=board label=tfd-archer valid=1 contained=1"
		grep -E '^TEST tc frame=241 action=probe label=tfd-archer-start .* opacity=([0-9]|[1-9][0-9])$' "$log" || return 1
	fi
	if covers 250; then
		grep -E '^TEST tc frame=250 action=probe label=tfd-archer-later .* opacity=([0-9]|[1-9][0-9])$' "$log" || return 1
	fi
}
