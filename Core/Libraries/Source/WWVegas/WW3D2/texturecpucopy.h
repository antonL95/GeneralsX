#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct TextureCpuCopy
{
	unsigned width = 0;
	unsigned height = 0;
	int format = 0;
	unsigned pitch = 0;
	std::vector<std::uint8_t> bytes;
};

struct TextureCpuCopyCounts
{
	std::uint64_t kept = 0;
	std::uint64_t used = 0;
	std::uint64_t gpuReads = 0;
	std::uint64_t checked = 0;
	std::uint64_t mismatched = 0;
};

class TextureCpuCopies
{
public:
	static void Enable(bool enabled);
	static bool Enabled();
	static bool Wanted(const char *name, unsigned bytesPerPixel);
	static void Keep(const char *name, unsigned width, unsigned height, int format, unsigned bytesPerPixel, const void *bits,
		unsigned pitch);
	static const TextureCpuCopy *Find(const char *name, unsigned width, unsigned height, int format);
	static void Count_Gpu_Read();
	static void Count_Use();
	static void Count_Check(bool matched);
	static TextureCpuCopyCounts Counts();
	static void Clear();
};
