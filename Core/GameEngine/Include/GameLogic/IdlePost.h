#pragma once

struct IdlePost
{
	enum class Phase : unsigned char { None, Held, Returning, PulledOff };
	enum class Step : unsigned char { Stay, GiveUp, WalkHome, Scan, Arrive };

	static constexpr unsigned int FRAMES_WITHOUT_TARGET = 2;
	static constexpr unsigned char MAXIMUM_WALKS = 4;

	Phase phase = Phase::None;
	bool waiting = false;
	unsigned char walks = 0;
	unsigned int waitingSince = 0;
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	float facing = 0.0f;
	float vision = 0.0f;

	void hold(float atX, float atY, float atZ, float angle, float sight)
	{
		if (phase != Phase::None)
			return;
		phase = Phase::Held;
		waiting = false;
		walks = 0;
		x = atX;
		y = atY;
		z = atZ;
		facing = angle;
		vision = sight;
	}

	struct Homeward
	{
		bool endsAttack;
		bool walks;
	};

	static bool isFree(bool orderInForce, bool ownTarget, bool humanBowHorde)
	{
		return !orderInForce && !ownTarget && !humanBowHorde;
	}

	bool acceptTake(bool wasFree, bool targetsEnemy, bool returnEnded)
	{
		if (!wasFree || !targetsEnemy)
			return false;
		if (returnEnded)
			phase = Phase::None;
		return true;
	}

	void changeOwner(bool anotherPlayer)
	{
		if (anotherPlayer)
			phase = Phase::None;
	}

	static Homeward homeward(bool withinCell, bool idle)
	{
		return {!idle, !withinCell};
	}

	bool beyondLeash(float targetX, float targetY, float ownRadius, float targetRadius) const
	{
		const float leash = vision + ownRadius + targetRadius;
		const float dx = targetX - x;
		const float dy = targetY - y;
		return dx * dx + dy * dy > leash * leash;
	}

	bool ownsLeash() const
	{
		return phase == Phase::Held || phase == Phase::Returning;
	}

	void startReturn()
	{
		phase = Phase::Returning;
		waiting = false;
		++walks;
	}

	void command(bool internal, bool attack)
	{
		if (!internal || !attack)
			phase = Phase::None;
		else if (phase == Phase::Returning)
		{
			phase = Phase::PulledOff;
			waiting = false;
		}
	}

	Step step(unsigned int frame, bool hasTarget, bool targetBeyondLeash, bool idle, bool atPost)
	{
		if (phase == Phase::Returning)
		{
			if (!idle)
				return Step::Scan;
			return atPost || walks >= MAXIMUM_WALKS ? Step::Arrive : Step::WalkHome;
		}
		if (phase == Phase::None)
			return Step::Stay;
		if (hasTarget || !idle)
		{
			waiting = false;
			return phase == Phase::Held && hasTarget && targetBeyondLeash ? Step::GiveUp : Step::Stay;
		}
		if (!waiting)
		{
			waiting = true;
			waitingSince = frame;
		}
		if (frame - waitingSince < FRAMES_WITHOUT_TARGET)
			return Step::Stay;
		if (phase == Phase::Held)
			return Step::WalkHome;
		phase = Phase::None;
		return Step::Stay;
	}
};
