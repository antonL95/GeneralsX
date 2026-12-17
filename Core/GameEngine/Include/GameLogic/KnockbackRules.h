#pragma once

#include <algorithm>
#include <cmath>

namespace KnockbackRules
{
constexpr float kPi = 3.14159265358979323846f;
constexpr float kHalfPi = kPi * 0.5f;
constexpr float kTwoPi = kPi * 2.0f;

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

inline float crushThrowAngle(float facingRadians, float dx, float dy)
{
	if (dx == 0.0f && dy == 0.0f)
		return facingRadians;
	const float delta = wrapAngle(std::atan2(dy, dx) - facingRadians);
	return facingRadians + std::clamp(delta, -kHalfPi, kHalfPi);
}

inline Velocity3D crushKnockbackVelocity(float facingRadians, float dx, float dy,
	float crushKnockback, float crushZFactor, float framesPerSecond)
{
	if (!(crushKnockback > 0.0f) || !(framesPerSecond > 0.0f))
		return { 0.0f, 0.0f, 0.0f };
	const float speed = crushKnockback / framesPerSecond;
	const float angle = crushThrowAngle(facingRadians, dx, dy);
	return { std::cos(angle) * speed, std::sin(angle) * speed, speed * crushZFactor };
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
