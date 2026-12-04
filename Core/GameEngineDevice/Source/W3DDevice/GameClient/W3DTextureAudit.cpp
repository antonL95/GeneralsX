#include "W3DDevice/GameClient/W3DTextureAudit.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <thread>

namespace TextureAudit
{
namespace
{
const std::set<unsigned> &Frames()
{
	static const std::set<unsigned> frames = [] {
		std::set<unsigned> parsed;
		const char *value = std::getenv("GENERALSX_TEXTURE_AUDIT");
		while (value != nullptr && *value != '\0')
		{
			char *end = nullptr;
			const unsigned long frame = std::strtoul(value, &end, 10);
			if (end != value)
				parsed.insert(static_cast<unsigned>(frame));
			value = std::strchr(value, ',');
			if (value != nullptr)
				++value;
		}
		return parsed;
	}();
	return frames;
}

void Refuse(const char *stage, const char *reason)
{
	std::fprintf(stderr, "TEST texture-audit refused stage=%s reason=%s\n", stage, reason);
	std::fflush(stderr);
	std::_Exit(3);
}
}

bool Hidden()
{
	static const bool hidden = [] {
		const char *value = std::getenv("GENERALSX_TEXTURE_AUDIT_HIDDEN");
		return value != nullptr && std::strcmp(value, "1") == 0;
	}();
	return hidden;
}

bool Wanted(unsigned frame)
{
	return Frames().count(frame) != 0;
}

void Start_Watchdog()
{
	if (!Hidden())
		return;
	unsigned seconds = HiddenTimeoutSeconds;
	if (const char *value = std::getenv("GENERALSX_TEXTURE_AUDIT_TIMEOUT"))
	{
		const unsigned long asked = std::strtoul(value, nullptr, 10);
		if (asked > 0 && asked < seconds)
			seconds = static_cast<unsigned>(asked);
	}
	std::fprintf(stderr, "TEST texture-audit hidden timeout=%u\n", seconds);
	std::thread([seconds] {
		std::this_thread::sleep_for(std::chrono::seconds(seconds));
		std::fprintf(stderr, "TEST texture-audit timeout seconds=%u\n", seconds);
		std::fflush(stderr);
		std::_Exit(124);
	}).detach();
}

void Require_Hidden(const char *stage, bool layer, bool windowed, bool audio, bool mainHidden, bool deviceHidden)
{
	if (!Hidden())
		return;
	if (!layer)
		Refuse(stage, "needs-renderer-metal");
	if (!windowed)
		Refuse(stage, "needs-win");
	if (audio)
		Refuse(stage, "needs-noaudio");
	if (!mainHidden)
		Refuse(stage, "main-window-shown");
	if (!deviceHidden)
		Refuse(stage, "device-window-shown");
}
}
