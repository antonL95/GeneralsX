#pragma once

#include "Lib/BaseType.h"

inline Bool refuseWith(const char** refusal, const char* check)
{
	if (refusal)
		*refusal = check;
	return FALSE;
}
