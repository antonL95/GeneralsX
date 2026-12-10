#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>
#include <cstring>

#include "Common/AudioEventRTS.h"
#include "Common/DynamicAudioEventInfo.h"
#include "Common/GameMemory.h"
#include "GameLogic/LogicEvents.h"
#include "Common/GameAudio.h"
#include "Common/MiscAudio.h"
#include "GameLogic/GameLogic.h"

namespace
{
void probeSharedEvent()
{
	if (!TheAudio || !TheGameLogic)
		return;
	AsciiString chosen;
	for (const auto& entry : TheAudio->getAllAudioEvents())
	{
		const AudioEventInfo* info = entry.second;
		if (info->m_soundType != AT_SoundEffect || info->m_sounds.size() < 2 || BitIsSet(info->m_control, AC_LOOP))
			continue;
		if (chosen.isEmpty() || strcmp(entry.first.str(), chosen.str()) < 0)
			chosen = entry.first;
	}
	static AudioEventRTS shared;
	shared.setEventName(chosen);
	TheAudio->setHeadlessVirtualPlayback(TRUE);
	shared.setPlayingAudioIndex(-2);
	TheGameLogic->playSharedSound(shared);
	RetailTestCommands::deferAfterDrain([]()
	{
		const Int index = shared.getPlayingAudioIndex();
		std::fprintf(stderr, "TEST logic-audio shared written=%d index=%d name=%s\n", index != -2 ? 1 : 0, index, shared.getEventName().str());
	});
}

void probeDropInfo()
{
	DynamicAudioEventInfo* dropped = newInstance(DynamicAudioEventInfo);
	{
		LogicEventBuffer buffer;
		buffer.append(AudioEventInfoAdd{dropped});
		buffer.clear();
	}
	DynamicAudioEventInfo* next = newInstance(DynamicAudioEventInfo);
	std::fprintf(stderr, "TEST logic-audio drop-info freed=%d\n", next == dropped ? 1 : 0);
	deleteInstance(next);
}

void logicAudio(const RetailTestCommands::Context& ctx)
{
	if (std::strcmp(ctx.argument, "shared") == 0)
		probeSharedEvent();
	else if (std::strcmp(ctx.argument, "drop-info") == 0)
		probeDropInfo();
	else if (std::strcmp(ctx.argument, "handle") == 0)
		std::fprintf(stderr, "TEST logic-audio handle=none\n");
}
}
#endif

namespace RetailTestCommands
{
void registerRetailLogicAudioTestCommands()
{
#if !RTS_GENERALS
	registerAction("logic-audio", logicAudio);
#endif
}
}
