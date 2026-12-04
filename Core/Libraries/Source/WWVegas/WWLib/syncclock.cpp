#include "syncclock.h"

#include "WWCommon.h"

float SyncClock::LogicFrameTimeMs = 1000.0f / WWSyncPerSecond;
float SyncClock::FractionalSyncMs = 0.0f;
unsigned int SyncClock::SyncTime = 0;
unsigned int SyncClock::PreviousSyncTime = 0;

void SyncClock::Update_Logic_Frame_Time(float milliseconds)
{
	LogicFrameTimeMs = milliseconds;
	FractionalSyncMs += milliseconds;
}

void SyncClock::Sync(bool step)
{
	PreviousSyncTime = SyncTime;

	if (step)
	{
		unsigned int integralSyncMs = (unsigned int)FractionalSyncMs;
		FractionalSyncMs -= integralSyncMs;
		SyncTime += integralSyncMs;
	}
}
