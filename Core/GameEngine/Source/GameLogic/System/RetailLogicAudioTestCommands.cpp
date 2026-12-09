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
	static AudioEventRTS shared = TheAudio->getMiscAudio()->m_allCheerSound;
	AudioEventRTS direct = shared;
	TheAudio->addAudioEvent(&direct);
	TheGameLogic->playSharedSound(shared);
	RetailTestCommands::deferAfterDrain([direct]()
	{
		std::fprintf(stderr, "TEST logic-audio shared written=%d\n", shared.getPlayingAudioIndex() == direct.getPlayingAudioIndex() ? 1 : 0);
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
