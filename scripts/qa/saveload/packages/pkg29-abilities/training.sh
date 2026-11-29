expect_disguise_wave() {
	awk -v frame="frame=$1" -v mounted="mounted=$2" -v disguised="disguised=$3" '$1 == "TEST" && $2 == "pkg29" && $3 == "disguise" && $4 == frame && $5 == "active=1" && $6 == mounted && $7 == disguised {
		split($8, field, "=")
		opacity = field[2] + 0
		if (opacity >= 0.499 && opacity <= 1.0) found = 1
	} END { exit !found }' "$log"
}

check() {
	if covers 196; then
		expect 'TEST pkg29 strafe cast frame=196 valid=0 ready=1'
		expect 'TEST pkg29 strafe frame=197 alive=0 attacking=0 idle=0 x=0.0 y=0.0'
		expect 'TEST pkg29 strafe cast frame=198 valid=1 ready=1'
		expect 'TEST pkg29 strafe reload frame=209 ready=0'
	fi
	if covers 244; then
		grep -E '^TEST pkg29 strafe frame=244 alive=1 attacking=1 idle=0 ' "$log" || return 1
	fi
	if covers 430; then
		expect 'TEST pkg29 strafe frame=430 alive=0 attacking=0 idle=0 x=0.0 y=0.0' || return 1
		grep -E '^TEST health 430 PlyrCreeps Pkg29StrafeInside 0 id=[0-9]+ health=[1-9][0-9]{0,4}\.[0-9]+ ' "$log" || return 1
		grep -E '^TEST health 430 Player_1 Pkg29StrafeOutside 0 id=[0-9]+ health=100000\.00 ' "$log" || return 1
	fi
	if covers 800; then
		grep -E '^TEST pkg29 strafe frame=310 alive=1 attacking=1 ' "$log" || return 1
		expect 'TEST pkg29 strafe frame=800 alive=0 attacking=0 idle=0 x=0.0 y=0.0'
		dragon=$(sed -n 's/^TEST damage frame=[0-9][0-9]* weapon=DragonStrikeStrafeWeapon .* source=\([0-9][0-9]*\) victim=[0-9][0-9]*(Pkg29StrafeInside) .*/\1/p' "$log" | head -n 1)
		test -n "$dragon" || return 1
		awk -v dragon="$dragon" '/^TEST cooldown frame=[0-9]+ weapon=DragonStrikeStrafeWeapon / && $5 == "source=" dragon && / phase=between / {
			frame = substr($3, 7) + 0
			if (shots == 0 && frame != 277) bad = 1
			if (shots > 0 && frame - previous != 6) bad = 1
			shots++
			previous = frame
		}
		END { if (shots < 3 || bad) exit 1 }' "$log" || return 1
	fi
	if covers 213; then
		expect 'TEST pkg29 disguise frame=213 active=0 mounted=0 disguised=0 opacity=1.000'
	fi
	if covers 244; then
		expect_disguise_wave 244 0 0 || return 1
	fi
	if covers 280; then
		grep -E '^TEST pkg29 disguise frame=280 active=1 mounted=1 disguised=1 opacity=0\.[0-9]+$' "$log" || return 1
		expect 'TEST pkg29 disguise frame=345 active=0 mounted=1 disguised=1 opacity=1.000'
		expect 'TEST pkg29 disguise frame=670 active=0 mounted=1 disguised=0 opacity=1.000'
		expect_disguise_wave 1010 1 1 || return 1
		expect 'TEST pkg29 disguise frame=1170 active=0 mounted=0 disguised=0 opacity=1.000'
	fi
	if covers 1110; then
		expect 'TEST pkg29 disguise frame=1030 active=0 mounted=1 disguised=1 opacity=1.000'
		expect 'TEST pkg29 disguise frame=1110 active=0 mounted=1 disguised=0 opacity=1.000'
	fi
	if covers 229; then
		expect 'TEST pkg29 deflect frame=229 module=1 active=0 hp=150.0'
		grep -E '^TEST projectile frame=241 weapon=Pkg29MarkedShot .*projectile=GoodFactionFireArrow .*warhead=Pkg29DeflectWarhead ' "$log" || return 1
	fi
	if covers 244; then
		expect 'TEST pkg29 deflect frame=244 module=1 active=1 hp=150.0'
	fi
	if covers 280; then
		expect 'TEST pkg29 deflect frame=280 module=1 active=1 hp=150.0'
		grep -E '^TEST projectile frame=281 weapon=Pkg29PlainShot .*projectile=Pkg29PlainProjectile .*warhead=Pkg29DeflectWarhead ' "$log" || return 1
		expect 'TEST pkg29 deflect frame=320 module=1 active=1 hp=130.0'
		expect 'TEST pkg29 deflect frame=335 module=1 active=0 hp=130.0'
		expect 'TEST pkg29 deflect frame=430 module=1 active=0 hp=110.0'
		expect 'TEST pkg29 deflect frame=444 module=1 active=1 hp=110.0'
		expect 'TEST pkg29 deflect frame=464 module=1 active=0 hp=110.0'
		expect 'TEST pkg29 deflect frame=534 module=1 active=1 hp=110.0'
	fi
	if covers 197; then
		expect 'TEST pkg29 arrow cursor frame=197 armed=1 valid=0 cursor=GenericInvalid'
		expect 'TEST pkg29 arrow frame=199 ready=1 accepted=0 firing=0 paralyzed=0'
		expect 'TEST pkg29 arrow cursor frame=200 armed=1 valid=1 cursor=Bombard'
	fi
	if covers 244; then
		expect 'TEST pkg29 arrow frame=244 ready=0 accepted=1 firing=1 paralyzed=0'
		expect 'TEST pkg29 arrow health frame=244 owner=Player_1 hp=100000.000'
	fi
	if covers 360; then
		grep -E '^TEST pkg29 arrow frame=360 ready=0 accepted=[01] firing=1 paralyzed=0$' "$log"
		expect 'TEST pkg29 arrow health frame=360 owner=Player_1 hp=100000.000'
		expect 'TEST pkg29 arrow health frame=360 owner=PlyrCreeps hp=85300.000'
	fi
	if covers 480; then
		grep -E '^TEST pkg29 arrow frame=480 ready=0 accepted=[01] firing=0 paralyzed=0$' "$log"
	fi
	if covers 511; then
		expect 'TEST pkg29 arrow frame=511 ready=0 accepted=0 firing=0 paralyzed=0'
	fi
	if covers 555; then
		expect 'TEST pkg29 arrow frame=555 ready=0 accepted=1 firing=1 paralyzed=0'
		expect 'TEST pkg29 arrow frame=560 ready=0 accepted=1 firing=0 paralyzed=1'
	fi
	if covers 690; then
		expect 'TEST pkg29 arrow frame=690 ready=0 accepted=1 firing=1 paralyzed=0'
	fi
	if covers 1080; then
		expect 'TEST pkg29 arrow cursor frame=1006 armed=1 valid=0 cursor=GenericInvalid'
		expect 'TEST pkg29 arrow frame=1008 ready=1 accepted=0 firing=0 paralyzed=0'
		expect 'TEST pkg29 arrow cursor frame=1012 armed=1 valid=1 cursor=Bombard'
		expect 'TEST pkg29 arrow frame=1080 ready=0 accepted=1 firing=1 paralyzed=0'
	fi
	if covers 1280; then
		grep -E '^TEST mods 1215 object .*\(ArnorFarm\) .* production=1\.000 ' "$log"
		expect 'TEST pkg29 arrow frame=1217 ready=1 accepted=0 firing=0 paralyzed=0'
		grep -E '^TEST mods 1280 object .*\(ArnorFarm\) .* production=3\.000 .*lists=.*MalbethPreparations' "$log"
	fi
	if covers 220; then
		expect 'TEST pkg29 poultry cursor frame=220 armed=1 valid=0 cursor=GenericInvalid'
		expect 'TEST pkg29 poultry frame=222 ready=1 accepted=0 active=0'
		expect 'TEST pkg29 poultry cursor frame=236 armed=1 valid=1 cursor=Bombard'
	fi
	if covers 244; then
		grep -E '^TEST pkg29 poultry frame=244 ready=1 accepted=[01] active=1$' "$log"
		expect 'TEST pkg29 poultry count frame=244 object=animals player=* living=0'
	fi
	if covers 290; then
		expect 'TEST pkg29 poultry count frame=290 object=animals player=* living=1'
		expect 'TEST pkg29 poultry count frame=290 object=Pkg29PoultryTarget player=PlyrCreeps living=0'
		expect 'TEST pkg29 poultry count frame=290 object=Pkg29PoultryTarget player=Player_1 living=1'
		grep -E '^TEST pkg29 poultry object frame=290 name=Chicken_Replacement neutral=1 .* hp=1\.0/1\.0 xp=0\.0 upgrades=0$' "$log"
		grep -E '^TEST pkg29 poultry frame=295 ready=0 accepted=[01] active=0$' "$log"
	fi
	if covers 580; then
		expect 'TEST pkg29 poultry count frame=580 object=animals player=* living=0'
		expect 'TEST pkg29 poultry count frame=580 object=Pkg29PoultryTarget player=PlyrCreeps living=0'
	fi
	if covers 670; then
		expect 'TEST pkg29 poultry frame=636 ready=1 accepted=1 active=1'
		expect 'TEST pkg29 poultry count frame=670 object=Pkg29PoultryTarget player=PlyrCreeps living=0'
		grep -E '^TEST pkg29 poultry count frame=670 object=animals player=\* living=[01]$' "$log"
		expect 'TEST pkg29 poultry frame=675 ready=0 accepted=1 active=0'
	fi
	if covers 1000; then
		expect 'TEST pkg29 poultry frame=965 ready=1 accepted=1 active=1'
		expect 'TEST pkg29 poultry count frame=1000 object=Pkg29PoultryTarget player=PlyrCreeps living=0'
	fi
	if covers 225; then
		expect 'TEST pkg29 swoop object frame=225 valid=0 accepted=0'
		expect 'TEST pkg29 swoop location frame=227 valid=0 accepted=0'
		expect 'TEST pkg29 swoop object frame=230 valid=1 accepted=1'
		expect 'TEST pkg29 swoop state frame=234 active=1 attacking=0 victim=0 hp=100000.0'
	fi
	if covers 244; then
		expect 'TEST pkg29 swoop state frame=244 active=1 attacking=1 victim=1 hp=100000.0'
	fi
	if covers 260; then
		expect 'TEST pkg29 swoop state frame=260 active=1 attacking=1 victim=1 hp=100000.0'
		expect 'TEST pkg29 swoop object frame=262 valid=0 accepted=0'
	fi
	if covers 420; then
		grep -E '^TEST pkg29 swoop state frame=420 active=1 attacking=1 victim=1 hp=[1-9][0-9]{0,4}\.0$' "$log"
	fi
	if covers 480; then
		expect 'TEST pkg29 swoop location frame=455 valid=1 accepted=1'
		expect 'TEST pkg29 swoop state frame=457 active=1 attacking=0 victim=0 hp=100000.0'
		grep -E '^TEST pkg29 swoop state frame=480 active=0 attacking=[01] victim=0 hp=100000\.0$' "$log"
	fi
	if covers 555; then
		expect 'TEST pkg29 swoop script frame=520 accepted=0'
		expect 'TEST pkg29 swoop script frame=535 accepted=1'
		grep -E '^TEST pkg29 swoop state frame=555 active=1 attacking=1 victim=1 hp=[0-9]+\.0$' "$log"
	fi
}
