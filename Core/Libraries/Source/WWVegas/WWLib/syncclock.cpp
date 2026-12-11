#include "syncclock.h"

#include "WWSyncRate.h"

float SyncClock::LogicFrameTimeMs = 1000.0f / static_cast<float>(WWSyncPerSecond);
float SyncClock::FractionalSyncMs = 0.0f;
unsigned int SyncClock::SyncTime = 0;
unsigned int SyncClock::PreviousSyncTime = 0;
unsigned int SyncClock::StepTime = 0;
unsigned int SyncClock::PreviousStepTime = 0;

void SyncClock::Update_Logic_Frame_Time(float milliseconds)
{
	LogicFrameTimeMs = milliseconds;
	FractionalSyncMs += milliseconds;
}

void SyncClock::Sync(bool step)
{
	PreviousStepTime = StepTime;
	PreviousSyncTime = SyncTime;

	if (step)
	{
		unsigned int integralSyncMs = (unsigned int)FractionalSyncMs;
		FractionalSyncMs -= integralSyncMs;
		StepTime += integralSyncMs;
	}

	SyncTime = StepTime + (unsigned int)FractionalSyncMs;
}
