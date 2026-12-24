#pragma once

#include <algorithm>

namespace KnockbackRules
{
constexpr float kPi = 3.14159265358979323846f;
constexpr float kHalfPi = kPi * 0.5f;
constexpr float kTwoPi = kPi * 2.0f;

struct MathOps
{
	float (*atan2)(float, float);
	float (*cos)(float);
	float (*sin)(float);
	float (*sqrt)(float);
	float (*ceil)(float);
};

struct CrushKnockbackSpec
{
	float amount;
	float zFactor;
};

enum class CrushLaunchKind
{
	None,
	CrushKnockback,
	RamPower,
};

struct Velocity3D
{
	float x;
	float y;
	float z;
};

enum class ImpactLandingOutcome
{
	DeadSplatted,
	AliveStunned,
};

inline CrushKnockbackSpec resolveCrushKnockback(bool hasHorde, float hordeAmount, float hordeZFactor,
	float memberAmount, float memberZFactor)
{
	if (hasHorde)
		return { hordeAmount, hordeZFactor };
	return { memberAmount, memberZFactor };
}

inline bool passesStunnedVictim(bool braced, bool victimStunned)
{
	return !braced && victimStunned;
}

inline bool endsAttackAfterTrampleThrow(bool inHorde, bool launchedVictim, bool victimDead,
	bool isAttacking, bool victimIsTarget, bool directObjectAttack)
{
	return !inHorde && launchedVictim && !victimDead && isAttacking && victimIsTarget && directObjectAttack;
}

enum class TargetSearch { Acquire, Order, HordeFirstPass, HordeFallback };

inline bool retryFlyingTargets(TargetSearch search, bool hordeMember, bool hasUnskippedCandidate, bool skippedFlyer)
{
	return search == TargetSearch::Order && !hordeMember && !hasUnskippedCandidate && skippedFlyer;
}

inline bool skipsNewVictimInFlight(TargetSearch search, bool fromAI, bool newTarget, bool victimInImpactFlight,
	bool alreadyHeld, bool hordeMember)
{
	if (!newTarget || !victimInImpactFlight)
		return false;
	if (search == TargetSearch::HordeFirstPass)
		return fromAI || !alreadyHeld;
	if (search == TargetSearch::HordeFallback)
		return hordeMember;
	return fromAI && !alreadyHeld;
}

inline CrushLaunchKind selectCrushLaunch(float crushKnockback, float ramPower, bool victimStunned)
{
	if (victimStunned)
		return CrushLaunchKind::None;
	if (crushKnockback > 0.0f)
		return CrushLaunchKind::CrushKnockback;
	if (ramPower > 0.0f)
		return CrushLaunchKind::RamPower;
	return CrushLaunchKind::None;
}

inline float wrapAngle(float radians)
{
	while (radians > kPi)
		radians -= kTwoPi;
	while (radians < -kPi)
		radians += kTwoPi;
	return radians;
}

inline float crushThrowAngle(float facingRadians, float dx, float dy, float (*atan2Fn)(float, float))
{
	if (dx == 0.0f && dy == 0.0f)
		return facingRadians;
	const float delta = wrapAngle(atan2Fn(dy, dx) - facingRadians);
	return facingRadians + std::clamp(delta, -kHalfPi, kHalfPi);
}

inline Velocity3D crushKnockbackVelocity(float facingRadians, float dx, float dy,
	float crushKnockback, float crushZFactor, float framesPerSecond, const MathOps& math)
{
	if (!(crushKnockback > 0.0f) || !(framesPerSecond > 0.0f))
		return { 0.0f, 0.0f, 0.0f };
	const float speed = crushKnockback / framesPerSecond;
	const float angle = crushThrowAngle(facingRadians, dx, dy, math.atan2);
	return { math.cos(angle) * speed, math.sin(angle) * speed, speed * crushZFactor };
}

inline unsigned int impactFlightFramesFromCurve(float dx, float dy, float dz,
	float height, float firstHeight, float secondHeight,
	float startHeight, float gravity, unsigned int ticks, const MathOps& math)
{
	if (ticks == 0u)
		return 3u;
	const float horizDist = math.sqrt(dx * dx + dy * dy);
	const float safeStartHeight = startHeight > 0.0f ? startHeight : 0.0f;
	const float safeHeight = height > 0.0f ? height : 0.0f;
	const float rawSpeed = (2.0f * safeHeight + horizDist + safeStartHeight) / static_cast<float>(ticks);
	const float minSpeed = gravity > 0.0f ? gravity : 0.0f;
	const float curveSpeed = rawSpeed > minSpeed ? rawSpeed : minSpeed;
	if (!(curveSpeed > 0.0f))
		return std::max(ticks, 3u);
	constexpr int kSamples = 16;
	float prevX = 0.0f;
	float prevY = 0.0f;
	float prevZ = 0.0f;
	float curveLength = 0.0f;
	for (int i = 1; i <= kSamples; ++i)
	{
		const float t = static_cast<float>(i) / static_cast<float>(kSamples);
		const float u = 1.0f - t;
		const float x = dx * t;
		const float y = dy * t;
		const float z = dz * t + 3.0f * t * u * safeHeight * (u * firstHeight + t * secondHeight);
		const float segX = x - prevX;
		const float segY = y - prevY;
		const float segZ = z - prevZ;
		curveLength += math.sqrt(segX * segX + segY * segY + segZ * segZ);
		prevX = x;
		prevY = y;
		prevZ = z;
	}
	const float rawFrames = math.ceil(curveLength / curveSpeed);
	const unsigned int frames = rawFrames > 3.0f ? static_cast<unsigned int>(rawFrames) : 3u;
	return std::min(frames, 360u);
}

inline unsigned int impactAirFramesAboveGround(unsigned int flightFrames)
{
	return flightFrames > 0u ? flightFrames - 1u : 0u;
}

inline bool metaImpactAllowsVictimLifeState(bool isDead, bool onlyWhenJustDied,
	bool hasLastDamageFrame, unsigned int lastDamageFrame, unsigned int currentFrame)
{
	if (!isDead)
		return !onlyWhenJustDied;
	return hasLastDamageFrame && currentFrame <= lastDamageFrame;
}

inline bool weaponImpactAllowsLaunch(float amount, bool isStunned, bool isImmobile, bool isAirborne,
	bool isEnclosed, float resistKnockback)
{
	return amount > 0.0f && !isStunned && !isImmobile && !isAirborne && !isEnclosed && resistKnockback < 1.0f;
}

inline ImpactLandingOutcome impactLandingOutcome(bool isDead)
{
	return isDead ? ImpactLandingOutcome::DeadSplatted : ImpactLandingOutcome::AliveStunned;
}
}
