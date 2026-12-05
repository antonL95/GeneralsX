#pragma once

#include "Lib/BaseType.h"

class Object;

namespace LogicRngTrace
{
struct Context
{
	unsigned objectId = 0;
	unsigned parentId = 0;
	const char* templateName = "-";
	const char* phase = "-";
};

class Scope
{
public:
	Scope(const Object* object, const char* phase, bool includeContainer = false);
	~Scope();

	Scope(const Scope&) = delete;
	Scope& operator=(const Scope&) = delete;

private:
	Context m_previous;
	bool m_active;
};

void record(const char* type, const char* file, int line, double minimum, double maximum,
	double result, UnsignedInt raw, bool advancesLogicRng, const void* returnAddress);
}
