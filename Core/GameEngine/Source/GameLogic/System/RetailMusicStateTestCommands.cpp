#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if RTS_ZEROHOUR
#include <cstdio>

#include "Common/GameAudio.h"
#include "GameClient/RetailMusicScripts.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"

namespace
{
void musicState(const RetailTestCommands::Context& context)
{
	const RetailMusicScripts::State& state = TheScriptEngine->retailMusic();
	const RetailMusicScripts::Track* track = nullptr;
	if (!state.general.empty())
		track = &state.general.back();
	else if (!state.scripted.empty())
		track = &state.scripted.back();
	std::fprintf(stderr, "TEST music-state frame=%u active=%d track=%s pending=%d flags=%d handle=%d\n",
		static_cast<unsigned>(context.frame), RetailMusicScripts::isActive() ? 1 : 0,
		track ? track->name.str() : "-", static_cast<int>(state.pending.size()),
		static_cast<int>(state.flags.size()), state.handle >= AHSV_FirstHandle ? 1 : 0);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailMusicStateTestCommands()
{
#if RTS_ZEROHOUR
	registerAction("music-state", musicState);
#endif
}
}
