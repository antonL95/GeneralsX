#include "PreRTS.h"

#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/FileSystem.h"
#include "Common/GameAudio.h"
#include "Common/MessageStream.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RetailClientAudio.h"
#include "GameClient/RetailLargeGroupAudio.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <vector>

namespace
{
void traceAudioRequestFiles(const char* name)
{
	AudioEventRTS event{AsciiString(name)};
	TheAudio->getInfoForAudioEvent(&event);
	const AudioEventInfo* info = event.getAudioEventInfo();
	if (!info)
		return;
	for (Int i = 0; i < static_cast<Int>(info->m_sounds.size()); ++i)
	{
		event.setPlayingAudioIndex(i - 1);
		event.generateFilename(FALSE);
		const AsciiString filename = event.getFilename();
		std::fprintf(stderr, "AUDIO REQUEST %s %s %d\n", name, filename.str(),
			TheFileSystem->doesFileExist(filename.str()) ? 1 : 0);
	}
}

void traceAudioPicks(const char* name)
{
	AudioEventRTS event{AsciiString(name)};
	TheAudio->getInfoForAudioEvent(&event);
	const AudioEventInfo* info = event.getAudioEventInfo();
	for (Int i = 0; i < 64; ++i)
	{
		if (info)
		{
			event.setPlayingAudioIndex(-1);
			event.generateFilename();
			std::fprintf(stderr, "AUDIO PICK %s file %s\n", name, event.getFilename().str());
		}
		else
		{
			std::vector<AsciiString> children;
			Bool loop = FALSE;
			if (RetailLargeGroupAudio::expandMultiSound(name, children, loop) && children.size() == 1)
				std::fprintf(stderr, "AUDIO PICK %s expand %s\n", name, children.front().str());
		}
	}
	if (!info)
	{
		for (Int i = 0; i < 64; ++i)
		{
			const AsciiString track = RetailLargeGroupAudio::chooseMultiSoundTrack(name);
			std::fprintf(stderr, "AUDIO PICK %s track %s\n", name, track.str());
		}
	}
}

void traceAnimationCulling(Drawable& drawable)
{
	const Coord3D previous = *TheAudio->getListenerPosition();
	const Coord3D origin = *drawable.getPosition();
	const Coord3D orientation{0.0f, 1.0f, 0.0f};
	const auto step = [&](Real x, Real z)
	{
		const Coord3D microphone{origin.x + x, origin.y, origin.z + z};
		TheAudio->setListenerPosition(&microphone, &orientation);
		RetailClientAudio::stepAnimationCulling(microphone);
	};
	const auto report = [&](const char* phase)
	{
		std::fprintf(stderr, "AUDIO CULL %s parked=%zu\n", phase,
			RetailClientAudio::parkedAnimationEntries(drawable.getID()));
	};
	RetailClientAudio::resetAnimationCulling();
	step(5000.0f, 0.0f);
	RetailClientAudio::cullAnimationEntries(drawable);
	report("far");
	step(5060.0f, 0.0f);
	report("moved60");
	step(5062.0f, 0.0f);
	report("moved62");
	RetailClientAudio::resetAnimationCulling();
	step(0.0f, 5000.0f);
	RetailClientAudio::cullAnimationEntries(drawable);
	report("above");
	RetailClientAudio::resetAnimationCulling();
	step(0.0f, 0.0f);
	RetailClientAudio::cullAnimationEntries(drawable);
	report("near");
	drawable.setDrawableHidden(TRUE);
	RetailClientAudio::cullAnimationEntries(drawable);
	report("hidden");
	drawable.setDrawableHidden(FALSE);
	RetailClientAudio::resetAnimationCulling();
	TheAudio->setListenerPosition(&previous, &orientation);
}

void probeLogicalSeed()
{
	AudioEventInfo& info = *newInstance(AudioEventInfo);
	info.m_control = AC_LOOP | AC_RANDOM;
	info.m_soundType = AT_SoundEffect;
	for (const char* name : {"a", "b", "c", "d", "e", "f", "g", "h"})
		info.m_sounds.emplace_back(name);
	AudioEventRTS first{AsciiString("LogicalSeedProbe")};
	first.setAudioEventInfo(&info);
	first.setIsLogicalAudio(TRUE);
	first.captureLogicalSeed();
	first.generateFilename();
	for (Int i = 0; i < 5; ++i)
		GameLogicRandomValue(0, 1000);
	AudioEventRTS frozen(first);
	AudioEventRTS expected(first);
	expected.clearLogicalSeed();
	expected.generateFilename();
	frozen.generateFilename();
	first.prepareNextLoop();
	std::fprintf(stderr, "TEST audio-loop logical-seed second=%s expected=%s frozen=%s seed=%d\n",
		first.getFilename().str(), expected.getFilename().str(), frozen.getFilename().str(), first.hasLogicalSeed() ? 1 : 0);
	deleteInstance(&info);
}

void handleAudioLoop(const RetailTestCommands::Context& ctx)
{
	const std::string_view cmd = ctx.action.substr(sizeof("audio-loop-") - 1);
	if (cmd == "logical-seed")
	{
		probeLogicalSeed();
		return;
	}
	if (cmd == "request-file")
	{
		if (TheAudio && TheFileSystem)
			traceAudioRequestFiles(ctx.argument);
		return;
	}
	if (cmd == "listener")
	{
		if (!TheAudio || !TheTacticalView)
			return;
		const Coord3D camera = TheTacticalView->get3DCameraPosition();
		const Coord3D& lookAt = TheTacticalView->getPosition();
		const Coord3D* listener = TheAudio->getListenerPosition();
		std::fprintf(stderr, "AUDIO LISTENER frame=%u camera=%.1f,%.1f,%.1f lookat=%.1f,%.1f,%.1f listener=%.1f,%.1f,%.1f\n",
			ctx.frame, camera.x, camera.y, camera.z, lookAt.x, lookAt.y, lookAt.z, listener->x, listener->y, listener->z);
		return;
	}
	if (cmd == "anim-dirty")
	{
		Object* unit = ctx.requireObject(true);
		if (unit && unit->getDrawable() && TheAudio)
			traceAnimationCulling(*unit->getDrawable());
		return;
	}
	if (cmd == "anim-hide" || cmd == "anim-parked")
	{
		Object* unit = ctx.requireObject(true);
		if (!unit || !unit->getDrawable())
			return;
		if (cmd == "anim-hide")
		{
			RetailClientAudio::resetAnimationCulling();
			unit->getDrawable()->setDrawableHidden(TRUE);
		}
		else
			std::fprintf(stderr, "AUDIO CULL frames parked=%zu\n",
				RetailClientAudio::parkedAnimationEntries(unit->getDrawable()->getID()));
		return;
	}
	if (cmd == "picks")
	{
		if (TheAudio)
			traceAudioPicks(ctx.argument);
		return;
	}
	if (cmd == "trace")
	{
		if (!TheAudio)
			return;
		const std::string_view arg(ctx.argument);
		if (arg == "on")
		{
			TheAudio->setTraceEnabled(TRUE);
		}
		else if (arg == "virtual")
		{
			TheAudio->setTraceEnabled(TRUE);
			TheAudio->setHeadlessVirtualPlayback(TRUE);
		}
		else if (arg == "off")
		{
			TheAudio->setTraceEnabled(FALSE);
			TheAudio->setHeadlessVirtualPlayback(FALSE);
		}
		return;
	}
	if (cmd == "emitters")
	{
		if (!TheGameClient)
			return;
		for (Drawable* draw = TheGameClient->firstDrawable(); draw; draw = draw->getNextDrawable())
		{
			const AudioEventRTS* ambient = draw->getAmbientSound();
			if (!ambient || !std::strstr(ambient->getEventName().str(), ctx.argument))
				continue;
			const Coord3D* pos = draw->getPosition();
			std::fprintf(stderr, "AUDIO EMITTER event=%s x=%.0f y=%.0f playing=%d\n", ambient->getEventName().str(),
				pos->x, pos->y, ambient->isCurrentlyPlaying() ? 1 : 0);
		}
		return;
	}
	if (cmd == "gains")
	{
		if (TheAudio)
			TheAudio->dumpAudioGains(ctx.argument);
		return;
	}
	if (cmd == "status")
	{
		if (TheAudio)
			TheAudio->dumpAudioTraceStatus();
		return;
	}
	if (cmd == "music")
	{
		if (!TheAudio)
			return;
		AudioEventRTS event{AsciiString(ctx.argument)};
		TheAudio->addAudioEvent(&event);
		return;
	}
	if (cmd == "variation")
	{
		if (!TheAudio)
			return;
		AudioEventRTS event{AsciiString(ctx.argument)};
		TheAudio->getInfoForAudioEvent(&event);
		if (!event.getAudioEventInfo())
			return;
		event.generateFilename();
		event.generatePlayInfo();
		std::fprintf(stderr, "AUDIO VARIATION event=%s pitch=%.3f volume=%.3f\n",
			ctx.argument, event.getPitchShift(), event.getVolumeShift());
		return;
	}
	if (cmd == "beacon")
	{
		if (!TheMessageStream || !ctx.hasPosition)
			return;
		TheMessageStream->appendMessage(GameMessage::MSG_PLACE_BEACON)->appendLocationArgument(ctx.groundLocation());
		return;
	}
	if (cmd == "group-select" || cmd == "group-add")
	{
		if (!TheInGameUI || !TheMessageStream)
			return;
		RetailTestCommands::keepSelection();
		const Bool replace = cmd == "group-select";
		if (replace)
			TheInGameUI->deselectAllDrawables();
		GameMessage* message = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
		message->appendBooleanArgument(replace);
		const int count = std::atoi(ctx.argument);
		for (int index = 0; index < count; ++index)
		{
			auto member = ctx;
			member.ordinal = index;
			Object* unit = member.requireObject(true);
			if (!unit || !unit->getDrawable())
				continue;
			TheInGameUI->selectDrawable(unit->getDrawable());
			message->appendObjectIDArgument(unit->getID());
		}
		std::fprintf(stderr, "AUDIO GROUP frame=%u selected=%zu\n", ctx.frame,
			TheInGameUI->getAllSelectedDrawables()->size());
		return;
	}
	if (cmd == "group-move" || cmd == "group-attack")
	{
		if (!TheGameClient)
			return;
		Object* target = cmd == "group-attack" ? ctx.findTarget(true) : nullptr;
		if (cmd == "group-attack" && (!target || !target->getDrawable()))
			return;
		const Coord3D destination = target ? *target->getPosition() : ctx.groundLocation();
		const auto order = TheGameClient->evaluateContextCommand(target ? target->getDrawable() : nullptr,
			&destination, CommandTranslator::DO_COMMAND);
		const bool accepted = target ? order == GameMessage::MSG_DO_ATTACK_OBJECT : order == GameMessage::MSG_DO_MOVETO;
		std::fprintf(stderr, "AUDIO GROUP frame=%u %s=%d\n", ctx.frame, target ? "attack" : "move", accepted);
		return;
	}
	if (cmd == "advance-music")
	{
		if (TheAudio)
			TheAudio->advanceVirtualMusic(static_cast<Real>(std::atof(ctx.argument)));
		return;
	}
	if (cmd == "select")
	{
		Object* unit = ctx.requireObject(true);
		if (!unit || !unit->getDrawable() || !TheInGameUI || !TheMessageStream)
			return;
		RetailTestCommands::keepSelection();
		TheInGameUI->deselectAllDrawables();
		TheInGameUI->selectDrawable(unit->getDrawable());
		GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
		msg->appendBooleanArgument(TRUE);
		msg->appendObjectIDArgument(unit->getID());
		msg->appendBooleanArgument(TRUE);
		return;
	}
	if (cmd == "move")
	{
		Object* unit = ctx.requireObject(true);
		if (!unit || !unit->getDrawable() || !TheInGameUI || !TheMessageStream)
			return;
		if (!unit->getDrawable()->isSelected())
		{
			TheInGameUI->deselectAllDrawables();
			TheInGameUI->selectDrawable(unit->getDrawable());
		}
		const Coord3D dest = ctx.groundLocation();
		GameMessage* moveMsg = TheMessageStream->appendMessage(GameMessage::MSG_DO_MOVETO);
		moveMsg->appendLocationArgument(dest);
		PickAndPlayInfo info;
		pickAndPlayUnitVoiceResponse(TheInGameUI->getAllSelectedDrawables(), GameMessage::MSG_DO_MOVETO, &info);
		return;
	}
	if (cmd == "attack")
	{
		Object* unit = ctx.requireObject(true);
		if (!unit || !unit->getDrawable())
			return;
		DrawableList units{unit->getDrawable()};
		PickAndPlayInfo info;
		if (Object* target = ctx.findTarget(true); target && target->getDrawable())
			info.m_drawTarget = target->getDrawable();
		pickAndPlayUnitVoiceResponse(&units, GameMessage::MSG_DO_ATTACK_OBJECT, &info);
		return;
	}
	if (cmd == "condition")
	{
		Object* unit = ctx.requireObject(true);
		if (!unit)
			return;
		const std::string_view arg(ctx.argument);
		if (arg == "raising-on")
			unit->setModelConditionState(MODELCONDITION_RAISING_FLAG);
		else if (arg == "raising-off")
			unit->clearModelConditionState(MODELCONDITION_RAISING_FLAG);
		return;
	}
}
}
#endif

namespace RetailTestCommands
{
void registerRetailAudioLoopTestCommands()
{
#if !RTS_GENERALS
	registerPrefix("audio-loop-", handleAudioLoop);
#endif
}
}
