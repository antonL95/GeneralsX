#pragma once

#include "Lib/BaseType.h"

namespace UiTest
{
	void enable(const char *layout);
	void enableMotion(const char *spec);
	Bool isActive();
	void update();
	const char *capturePath(UnsignedInt drawnFrame);
	void markCaptured(UnsignedInt drawnFrame);
	void finishFrame();
}
