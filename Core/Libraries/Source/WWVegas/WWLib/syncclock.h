#pragma once

class SyncClock
{
public:
	static void Update_Logic_Frame_Time(float milliseconds);
	static void Sync(bool step);

	static unsigned int Get_Sync_Time() { return SyncTime; }
	static unsigned int Get_Previous_Sync_Time() { return PreviousSyncTime; }
	static unsigned int Get_Sync_Frame_Time() { return SyncTime - PreviousSyncTime; }
	static unsigned int Get_Fractional_Sync_Milliseconds() { return (unsigned int)FractionalSyncMs; }
	static unsigned int Get_Logic_Time_Milliseconds() { return SyncTime; }
	static float Get_Logic_Frame_Time_Milliseconds() { return LogicFrameTimeMs; }
	static float Get_Logic_Frame_Time_Seconds() { return LogicFrameTimeMs * 0.001f; }

	static unsigned int Get_Step_Time() { return StepTime; }
	static unsigned int Get_Previous_Step_Time() { return PreviousStepTime; }
	static unsigned int Get_Step_Frame_Time() { return StepTime - PreviousStepTime; }

private:
	static float LogicFrameTimeMs;
	static float FractionalSyncMs;
	static unsigned int SyncTime;
	static unsigned int PreviousSyncTime;
	static unsigned int StepTime;
	static unsigned int PreviousStepTime;
};
