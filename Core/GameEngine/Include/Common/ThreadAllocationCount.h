#pragma once

struct ThreadAllocationCount
{
	static unsigned long long &value()
	{
		static thread_local unsigned long long count = 0;
		return count;
	}
};
