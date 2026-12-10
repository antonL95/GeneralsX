#pragma once

#include <cstddef>
#include <cstdio>

#include "Lib/BaseType.h"

namespace RetailStepCrcLog
{
extern std::FILE* g_file;

inline bool enabled()
{
	return g_file != nullptr;
}

bool open(const char* path);
void write(UnsignedInt frame, UnsignedInt crc);
void beginScene(std::size_t index, const char* id);
void close();
}
