#pragma once

namespace ZeroHourUpgradeMaskLayout
{
	inline constexpr int CAPACITY = 1152;

	constexpr bool hasRoomFor(int nextBit)
	{
		return nextBit >= 0 && nextBit < CAPACITY;
	}

	constexpr int crcBytes(int upgradeCount, int maskBytes)
	{
		return upgradeCount <= 512 ? 64 : maskBytes;
	}
}
