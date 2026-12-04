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
	static unsigned int Get_Logic_Time_Milliseconds() { return SyncTime + (unsigned int)FractionalSyncMs; }
	static float Get_Logic_Frame_Time_Milliseconds() { return LogicFrameTimeMs; }
	static float Get_Logic_Frame_Time_Seconds() { return LogicFrameTimeMs * 0.001f; }

private:
	static float LogicFrameTimeMs;
	static float FractionalSyncMs;
	static unsigned int SyncTime;
	static unsigned int PreviousSyncTime;
};
