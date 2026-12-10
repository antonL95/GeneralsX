#include "PreRTS.h"
#include "GameLogic/RetailStepCrcLog.h"

namespace RetailStepCrcLog
{
std::FILE* g_file = nullptr;

bool open(const char* path)
{
	close();
	if (path == nullptr || path[0] == '\0')
		return false;
	g_file = std::fopen(path, "w");
	return g_file != nullptr;
}

void write(UnsignedInt frame, UnsignedInt crc)
{
	if (g_file == nullptr)
		return;
	std::fprintf(g_file, "%u %08X\n", frame, crc);
	std::fflush(g_file);
}

void beginScene(std::size_t index, const char* id)
{
	if (g_file == nullptr)
		return;
	std::fprintf(g_file, "S %zu %s\n", index, id);
	std::fflush(g_file);
}

void close()
{
	if (g_file == nullptr)
		return;
	std::fclose(g_file);
	g_file = nullptr;
}
}
