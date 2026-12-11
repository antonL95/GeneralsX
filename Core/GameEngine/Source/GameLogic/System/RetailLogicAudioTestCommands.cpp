#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>
#include <cstring>

#include "Common/AudioEventRTS.h"
#include "Common/DynamicAudioEventInfo.h"
#include "Common/GameMemory.h"
#include "GameLogic/LogicEvents.h"
#include "Common/GameAudio.h"
#include "Common/MiscAudio.h"
#include "GameLogic/GameLogic.h"
#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameLogic/Object.h"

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

namespace
{
namespace Package49
{
namespace
{
void dispatchFX(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject();
	if (!source)
		return;
	const std::string_view name = ctx.action.substr(sizeof("pkg49-fx:") - 1);
	const std::string fxName(name);
	const FXList* fx = TheFXListStore->findFXList(fxName.c_str());
	if (!fx)
		return;

	const Object* target = ctx.findTarget();
	std::fprintf(stderr, "PKG49 FX frame=%u %s\n", ctx.frame, fxName.c_str());
	if (target)
		FXList::doFXPos(fx, source->getPosition(), source->getTransformMatrix(), 0.0f,
			target->getPosition(), 0.0f, source, target);
	else
		FXList::doFXObj(fx, source);
	std::fprintf(stderr, "PKG49 FX end\n");
}

void heroCondition(const RetailTestCommands::Context& ctx)
{
	if (Object* hero = ctx.requireObject())
		hero->setModelConditionState(MODELCONDITION_CREATE_A_HERO_02);
}

void raisingFlag(const RetailTestCommands::Context& ctx)
{
	if (Object* unit = ctx.requireObject(true))
	{
		const std::string_view change(ctx.argument);
		const ModelConditionFlagType condition = change.starts_with("point") ? MODELCONDITION_EMOTION_POINTING :
			change.starts_with("melee") ? MODELCONDITION_WEAPONSET_TOGGLE_1 : MODELCONDITION_RAISING_FLAG;
		if (change.ends_with("on"))
			unit->setModelConditionState(condition);
		else
			unit->clearModelConditionState(condition);
	}
}

void voice(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject();
	if (!source || !source->getDrawable())
		return;
	DrawableList units{source->getDrawable()};
	if (const auto* partner = ctx.findTarget(); partner && partner->getDrawable())
		units.push_back(partner->getDrawable());
	const auto message = ctx.action == "pkg49-attack-voice" ?
		GameMessage::MSG_DO_ATTACK_OBJECT : GameMessage::MSG_CREATE_SELECTED_GROUP;
	pickAndPlayUnitVoiceResponse(&units, message);
}

void alliance(const RetailTestCommands::Context& ctx)
{
	Player* viewer = rts::getObservedOrLocalPlayer_Safe();
	Player* ally = ctx.findPlayer("PlyrCivilian");
	if (!viewer || !ally)
		return;
	if (std::string_view(ctx.argument) == "on")
		viewer->setPlayerRelationship(ally, ALLIES);
	else
		viewer->removePlayerRelationship(ally);
}
}

void registerActions()
{
	using namespace RetailTestCommands;
	registerPrefix("pkg49-fx:", dispatchFX);
	registerAction("pkg49-hero-condition", heroCondition);
	registerAction("pkg49-model-condition", raisingFlag);
	registerAction("pkg49-attack-voice", voice);
	registerAction("pkg49-select-voice", voice);
	registerAction("pkg49-alliance", alliance);
}
}
}

namespace RetailTestCommands
{
void registerRetailLogicAudioTestCommands()
{
	registerAction("logic-audio", logicAudio);
	Package49::registerActions();
}
}
