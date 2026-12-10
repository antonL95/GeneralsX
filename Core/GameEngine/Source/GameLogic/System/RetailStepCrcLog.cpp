#include "PreRTS.h"
#include "GameLogic/RetailStepCrcLog.h"

#include <climits>
#include <string>

namespace RetailStepCrcLog
{
std::FILE* g_file = nullptr;

namespace
{
std::string s_queuedScene;
UnsignedInt s_lastSceneFrame = UINT_MAX;
}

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
	if (g_file == nullptr || frame > s_lastSceneFrame)
		return;
	std::fprintf(g_file, "%u %08X\n", frame, crc);
	std::fflush(g_file);
}

void queueScene(std::size_t index, const char* id)
{
	s_queuedScene = "S " + std::to_string(index) + " " + id;
}

void beginGame()
{
	s_lastSceneFrame = UINT_MAX;
	if (g_file == nullptr || s_queuedScene.empty())
		return;
	std::fprintf(g_file, "%s\n", s_queuedScene.c_str());
	std::fflush(g_file);
	s_queuedScene.clear();
}

void endScene(UnsignedInt frame)
{
	s_lastSceneFrame = frame;
}

void close()
{
	if (g_file == nullptr)
		return;
	std::fclose(g_file);
	g_file = nullptr;
}
}
