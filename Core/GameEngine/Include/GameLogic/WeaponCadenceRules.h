#pragma once

#include <algorithm>
#include <cmath>

#include "Common/RotwkDuration.h"

namespace WeaponCadenceRules
{
inline constexpr unsigned MSECS_PER_FRAME = RotwkDuration::MSECS_PER_FRAME;
inline constexpr unsigned PRE_ATTACK_HEAD_START = 1;
inline constexpr unsigned STATE_CHANGE_FRAMES = 2;

inline constexpr bool canFinishAttack(unsigned preparedSet, unsigned activeSet)
{
	return preparedSet == activeSet;
}

template<class LostContact>
bool releaseReplacedAttack(unsigned preparedSet, unsigned activeSet, LostContact lostContact)
{
	return !canFinishAttack(preparedSet, activeSet) && lostContact();
}

inline constexpr unsigned wholeFrames(unsigned msecs)
{
	return msecs / MSECS_PER_FRAME;
}

inline constexpr unsigned preAttackFrames(unsigned msecs)
{
	return RotwkDuration::retailFrames(msecs);
}

inline constexpr unsigned shotCooldownFrames(unsigned delayMsecs, unsigned firingDurationMsecs)
{
	return std::max(wholeFrames(delayMsecs), preAttackFrames(firingDurationMsecs)) + STATE_CHANGE_FRAMES;
}

inline constexpr unsigned singleMeleeCooldownFrames(unsigned delayMsecs, unsigned firingDurationMsecs)
{
	const unsigned delay = preAttackFrames(delayMsecs);
	const unsigned firstLook = preAttackFrames(firingDurationMsecs) + 1;
	const unsigned missing = delay > firstLook ? delay - firstLook : 0;
	return firstLook + missing + missing % 2 + PRE_ATTACK_HEAD_START;
}

enum class FireOrigin : unsigned char { Attack, Triggered, Timed };

inline constexpr bool usesMemberTimers(FireOrigin origin, bool eligible)
{
	return origin == FireOrigin::Attack && eligible;
}

inline constexpr unsigned timedRepeatFrames(unsigned delayMsecs)
{
	return std::max(1u, preAttackFrames(delayMsecs));
}

inline constexpr unsigned memberShotCooldownFrames(bool melee, unsigned delayMsecs, unsigned firingDurationMsecs)
{
	const unsigned delay = preAttackFrames(delayMsecs);
	const unsigned firing = preAttackFrames(firingDurationMsecs);
	const unsigned earliestStart = melee ? std::max(delay, firing + 1) : delay > firing ? delay + 2 : firing + 1;
	return earliestStart + PRE_ATTACK_HEAD_START;
}

inline constexpr bool usesMemberCadence(bool hordeAnchor, bool hero, bool containedInHorde)
{
	return !hordeAnchor && !hero && containedInHorde;
}

inline constexpr bool appliesToMemberClip(bool preAttackPerShot, int clipSize, bool autoReloadsClip)
{
	return preAttackPerShot && clipSize > 0 && autoReloadsClip;
}

inline constexpr unsigned memberClipReloadFrames(unsigned snappedReloadFrames)
{
	return std::max(snappedReloadFrames, STATE_CHANGE_FRAMES);
}

inline constexpr bool appliesTo(bool preAttackPerShot, int clipSize, unsigned delayMsecs)
{
	return preAttackPerShot && clipSize == 0 && delayMsecs > 0;
}

inline constexpr bool usesSiegeRepeat(bool monster, bool hero, bool hordeOrMember, bool perShotCooldown,
	unsigned lastFireFrame)
{
	return !monster && !hero && !hordeOrMember && perShotCooldown && lastFireFrame != 0;
}

inline unsigned siegeRepeatDelay(unsigned delayMsecs, unsigned windupFrames, float rateOfFire)
{
	const float rate = rateOfFire > 0.0f ? rateOfFire : 1.0f;
	const unsigned delay = static_cast<unsigned>(std::ceil(delayMsecs / (MSECS_PER_FRAME * rate)));
	return delay + ((delay + windupFrames) & 1u);
}

struct RepeatingUnit
{
	bool horde = false;
	bool member = false;
	bool structure = false;
	bool monster = false;
	bool siegeRepeat = false;
};

struct RepeatingBlow
{
	bool ordered = false;
	bool melee = false;
	bool perShot = false;
	bool fixedDelay = false;
	bool randomWindUp = false;
};

inline constexpr bool repeatsSingleMelee(const RepeatingUnit& unit, const RepeatingBlow& blow)
{
	return blow.ordered && blow.melee && blow.perShot && blow.fixedDelay && !blow.randomWindUp &&
		!unit.horde && !unit.member && !unit.structure && !unit.siegeRepeat;
}

inline constexpr bool holdsBetweenShots(const RepeatingUnit& unit, const RepeatingBlow& blow)
{
	const bool single = !unit.horde && !unit.member && !unit.structure;
	return (single && !unit.monster) || repeatsSingleMelee(unit, blow);
}

inline constexpr bool holdsAimForShotCooldown(
	bool betweenShots, bool perShotCooldown, bool unitHolds, unsigned frame, unsigned possibleNextShotFrame)
{
	return betweenShots && perShotCooldown && unitHolds && frame + 1 < possibleNextShotFrame;
}

struct RankRepeat
{
	bool rangedMember = false;
	bool hero = false;
	bool perPosition = false;
	bool autoReload = false;
	int clipSize = 0;
	bool variableReload = false;
	unsigned idleReload = 0;
	bool sharedReload = false;
	bool hasPrevious = false;
	bool sameTarget = false;
	bool moving = false;
	float dx = 0;
	float dy = 0;
	float rate = 1;

	bool isRankBow() const
	{
		return rangedMember && !hero && perPosition && autoReload && clipSize == 1 && variableReload && !sharedReload;
	}

	bool reloadsEveryClip() const
	{
		return isRankBow() && idleReload > 0;
	}

	bool repeatsShot() const
	{
		return hasPrevious && sameTarget && !moving && dx == 0.0f && dy == 0.0f && rate == 1.0f;
	}

	bool applies() const
	{
		return isRankBow() && idleReload == 0 && repeatsShot();
	}

	bool repeatsByLook() const
	{
		return reloadsEveryClip() && repeatsShot();
	}
};

inline constexpr bool isAlwaysLoaded(int clipSize, unsigned longestReload)
{
	return clipSize <= 0 || longestReload == 0;
}

struct CompanionClip
{
	int clipSize = 0;
	unsigned longestReload = 0;
	bool reloadsItself = false;
	bool held = false;
	bool melee = false;
};

inline constexpr bool startsReloadWithRankShot(bool firedWeapon, const CompanionClip& clip)
{
	return !firedWeapon && clip.reloadsItself && !clip.held && !clip.melee &&
		!isAlwaysLoaded(clip.clipSize, clip.longestReload);
}

struct IdleReload
{
	static constexpr int NO_SLOT = -1;
	unsigned frame = 0;
	int rankBowSlot = NO_SLOT;

	void schedule(unsigned deadline, int slot, bool rankBow)
	{
		frame = deadline;
		rankBowSlot = rankBow ? slot : NO_SLOT;
	}

	template <typename Stream> void transfer(Stream& stream)
	{
		stream.xferUnsignedInt(&frame);
		stream.xferInt(&rankBowSlot);
	}
};

struct RankBowTurn
{
	unsigned look = 0;
	int longWindUpPercent = 0;
};

inline constexpr unsigned rankBowLook(unsigned bowReload, unsigned shortestReload, bool anotherLoaded)
{
	const auto step = [](unsigned reload) { return reload <= 5 ? 0 : reload <= 8 ? 1 : 2; };
	constexpr unsigned besideLoaded[] = {3, 7, 9};
	constexpr unsigned byShortest[][3] = {{5, 5, 5}, {7, 8, 8}, {9, 10, 9}};
	return anotherLoaded ? besideLoaded[step(bowReload)] : byShortest[step(bowReload)][step(shortestReload)];
}

inline constexpr int longRankWindUpPercent(unsigned look, bool onlyClip)
{
	switch (look)
	{
		case 5: return 6;
		case 8: return onlyClip ? 100 : 25;
		case 9: return onlyClip ? 0 : 20;
		case 10: return 75;
		default: return 0;
	}
}

inline constexpr bool holdsRankBow(unsigned frame, unsigned shot, unsigned look)
{
	return frame <= shot + look;
}

inline constexpr bool isLoadedAtBirth(int clipSize, unsigned longestReload, bool instantLoad)
{
	return isAlwaysLoaded(clipSize, longestReload) || instantLoad;
}

inline constexpr bool holdsNewbornRankBow(unsigned frame, unsigned birth, unsigned reload)
{
	const unsigned ready = RotwkDuration::clipReloadFrames(reload);
	return frame <= birth + ready + (ready & 1u);
}

struct SetChange
{
	bool sameWeapon = false;
	unsigned lastShot = 0;
	bool rankBow = false;
	bool loadsAtOnce = false;
	bool sharedBefore = false;
	bool sharedAfter = false;
};

inline constexpr bool remembersShot(const SetChange& change)
{
	return change.sameWeapon && change.lastShot != 0 && change.rankBow && !change.loadsAtOnce &&
		!change.sharedBefore && !change.sharedAfter;
}

template <typename Weapon, typename Load> void loadAfterSetChange(Weapon& weapon, const Weapon* remembered, Load load)
{
	if (remembered)
		weapon.rememberShotOf(*remembered);
	load(weapon);
}

inline constexpr unsigned changedRankBowWait(unsigned reload, unsigned sinceShot, bool anotherLoaded)
{
	const unsigned even = reload + (reload & 1u);
	const bool betweenLooks = anotherLoaded ? sinceShot == 1 || sinceShot == 5 : (sinceShot & 1u) != 0;
	if (!betweenLooks)
		return even;
	if (anotherLoaded)
		return reload | 1u;
	return reload <= 8 ? even + STATE_CHANGE_FRAMES : even;
}

inline constexpr unsigned rankRepeatWait(unsigned frame, unsigned ready, unsigned previousShot)
{
	const auto untilOddFrame = [](unsigned value) { return (value & 1u) ^ 1u; };
	const unsigned start = std::max(frame, ready + untilOddFrame(previousShot));
	return start - frame + untilOddFrame(start) + STATE_CHANGE_FRAMES;
}

inline constexpr bool usesFixedPerPositionReloadCadence(
	bool preAttackPerPosition, int clipSize, unsigned delayBetweenShots, unsigned firingDuration, unsigned preAttackRandomAmount,
	bool hordeMember)
{
	return preAttackPerPosition && clipSize > 0 && delayBetweenShots == 0 && firingDuration == 0 &&
		preAttackRandomAmount == 0 && !hordeMember;
}

inline constexpr bool waitsForReloadBeforeRepeatPreAttack(
	bool mobileSiegeLauncher, bool hasProjectileNugget, int clipSize, bool autoReloadsClip, bool preAttackPerShot,
	unsigned preAttackDelay, unsigned lastFireFrame)
{
	return mobileSiegeLauncher && hasProjectileNugget && clipSize == 1 && autoReloadsClip &&
		preAttackPerShot && preAttackDelay > 0 && lastFireFrame != 0;
}

inline constexpr bool isReadyForPreAttack(unsigned frame, unsigned possibleNextShotFrame, bool requiresCurrentFrameDeadline)
{
	const unsigned readyCheckFrame = requiresCurrentFrameDeadline ? frame : frame + 1u;
	return readyCheckFrame >= possibleNextShotFrame;
}

inline constexpr unsigned reloadReadyFrames(unsigned snappedReloadFrames)
{
	return snappedReloadFrames == 0 ? 0 : (snappedReloadFrames | 1u);
}

inline constexpr bool usesInitialReloadLength(bool holdsDuringReload, unsigned lastFireFrame)
{
	return !holdsDuringReload && lastFireFrame == 0;
}

inline constexpr bool timedIdleReload(unsigned idle)
{
	return idle > 1;
}

inline constexpr bool waitForIdleReloadAim(unsigned shot, unsigned idle, unsigned frame, unsigned ready)
{
	return shot != 0 && timedIdleReload(idle) && frame <= ready;
}

inline constexpr bool holdsForIdleReload(bool holds, unsigned shot, unsigned idle, unsigned frame)
{
	return holds && shot != 0 && timedIdleReload(idle) && frame - shot <= idle;
}

inline constexpr bool holdsForReload(bool holdsDuringReload, bool reloading, unsigned frame, unsigned possibleNextShotFrame)
{
	return holdsDuringReload && reloading && frame < possibleNextShotFrame;
}

inline constexpr unsigned reloadFireDelayFrames()
{
	return STATE_CHANGE_FRAMES;
}

inline constexpr unsigned clipReloadCadence(unsigned snappedReloadFrames)
{
	return snappedReloadFrames == 0 ? 0 : reloadReadyFrames(snappedReloadFrames) + reloadFireDelayFrames();
}

inline bool sameAttackPosition(bool hasPrevious, float prevSrcX, float prevSrcY, float srcX, float srcY,
	bool hasTarget, float prevDstX, float prevDstY, float dstX, float dstY)
{
	if (!hasPrevious)
		return false;
	constexpr float epsilonSq = 0.01f;
	const float dsx = srcX - prevSrcX;
	const float dsy = srcY - prevSrcY;
	if (dsx * dsx + dsy * dsy > epsilonSq)
		return false;
	if (hasTarget)
	{
		const float ddx = dstX - prevDstX;
		const float ddy = dstY - prevDstY;
		if (ddx * ddx + ddy * ddy > epsilonSq)
			return false;
	}
	return true;
}

template<class Weapon>
bool keepWeaponForReload(const Weapon* current, unsigned frame)
{
	return current && current->isHoldingMovementForReload(frame);
}
}
