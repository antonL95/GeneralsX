#include "PreRTS.h"
#include "Common/AudioRandomValue.h"
#include "fixed_clock_compat.h"
#include "GameClient/RetailMusicScripts.h"

#include "Common/AudioAffect.h"
#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/GameAudio.h"
#include "Common/LatchRestore.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RetailFileLayers.h"
#include "Common/Xfer.h"
#include "GameClient/ClientRandomValue.h"
#include "GameClient/RetailEva.h"
#include "GameClient/RetailLargeGroupAudio.h"
#include "GameLogic/BfmeScriptRules.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/ScriptConditions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/SidesList.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <utility>
#include <vector>

using RetailMusicScripts::Counter;
using RetailMusicScripts::MusicCommand;
using RetailMusicScripts::State;
using RetailMusicScripts::Track;

namespace
{
State& state()
{
	return TheScriptEngine->retailMusic();
}

Bool activeForClient()
{
	return RetailFileLayers::enabled() && !TheGlobalData->m_headless && TheAudio && TheAudio->isOn(AudioAffect_Music);
}

Track* currentTrack()
{
	if (!state().general.empty())
		return &state().general.back();
	if (!state().scripted.empty())
		return &state().scripted.back();
	return nullptr;
}

void notify(Track& track)
{
	track.remaining = 0;
	if (track.flag.isNotEmpty())
		state().flags[track.flag] = TRUE;
}

void play(Bool fadeIn)
{
	Track* track = currentTrack();
	if (!track)
		return;
	if (track->remaining <= 0)
	{
		notify(*track);
		return;
	}
	AudioEventRTS event(RetailLargeGroupAudio::chooseMultiSoundTrack(track->name));
	if (!TheAudio->isValidAudioEvent(&event) || event.getAudioEventInfo()->m_soundType != AT_Music)
	{
		notify(*track);
		return;
	}
	event.setPlayMusicOnce();
	event.setShouldFade(fadeIn);
	if (const Player* local = ThePlayerList->getLocalPlayer())
		event.setPlayerIndex(local->getPlayerIndex());
	state().handle = TheGameLogic->startSound(event);
	const Real lengthMs = TheAudio->getAudioLengthMS(&event);
	const UnsignedInt lengthFrames = lengthMs > 0.0f
		? std::max<UnsignedInt>(1u, static_cast<UnsignedInt>((lengthMs * LOGICFRAMES_PER_SECOND) / 1000.0f + 0.5f))
		: 1u;
	state().trackStartFrame = TheGameLogic->getFrame();
	state().trackEndFrame = state().trackStartFrame + lengthFrames;
	state().trackPlaying = true;
}

void apply(MusicCommand command)
{
	const auto type = command.type;
	ScriptEngine::traceRotwk(FALSE, type, command.track.remaining);
	const Bool scripted = type == ScriptAction::MUSIC_SCRIPT_PLAY_TRACK_FINITE_TIMES_AND_NOTIFY ||
		type == ScriptAction::MUSIC_SCRIPT_PUSH_TRACK_FINITE_TIMES_AND_NOTIFY || type == ScriptAction::MUSIC_SCRIPT_POP_MUSIC;
	auto& stack = scripted ? state().scripted : state().general;
	if (type == ScriptAction::MUSIC_RETURN_TO_MUSIC_SCRIPTING)
	{
		if (state().general.empty())
			return;
		state().general.clear();
	}
	else if (type == ScriptAction::AUDIO_POP_MUSIC || type == ScriptAction::MUSIC_SCRIPT_POP_MUSIC)
	{
		if (stack.empty())
			return;
		stack.pop_back();
	}
	else
	{
		if (command.track.flag.isNotEmpty())
			state().flags[command.track.flag] = FALSE;
		const Bool push = type == ScriptAction::MUSIC_PUSH_TRACK_FINITE_TIMES_AND_NOTIFY ||
			type == ScriptAction::MUSIC_SCRIPT_PUSH_TRACK_FINITE_TIMES_AND_NOTIFY;
		if (!push && !stack.empty())
			stack.pop_back();
		stack.push_back(std::move(command.track));
	}
	if (scripted && !state().general.empty())
		return;
	TheGameLogic->stopAudioHandle(command.fadeOut ? AHSV_StopTheMusicFade : AHSV_StopTheMusic);
	state().handle = AHSV_NoSound;
	state().trackPlaying = false;
	state().trackStartFrame = 0;
	state().trackEndFrame = 0;
	play(command.fadeIn);
}

template<typename Value, typename Transfer>
void xferList(Xfer* xfer, std::vector<Value>& values, Transfer transfer)
{
	UnsignedInt count = values.size();
	xfer->xferUnsignedInt(&count);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		values.clear();
		for (UnsignedInt i = 0; i < count; ++i)
		{
			Value value{};
			transfer(value);
			values.push_back(std::move(value));
		}
		return;
	}
	for (Value& value : values)
		transfer(value);
}

template<typename Value, typename Transfer>
void xferNamed(Xfer* xfer, std::map<AsciiString, Value>& values, Transfer transfer)
{
	std::vector<std::pair<AsciiString, Value>> entries(values.begin(), values.end());
	xferList(xfer, entries, [&](auto& entry) {
		xfer->xferAsciiString(&entry.first);
		transfer(entry.second);
	});
	if (xfer->getXferMode() == XFER_LOAD)
		values = std::map<AsciiString, Value>(entries.begin(), entries.end());
}

void xferTrack(Xfer* xfer, Track& track)
{
	xfer->xferAsciiString(&track.name);
	xfer->xferAsciiString(&track.flag);
	xfer->xferInt(&track.remaining);
}

MusicCommand commandFor(ScriptAction& action)
{
	const auto type = action.getActionType();
	if (type == ScriptAction::AUDIO_POP_MUSIC || type == ScriptAction::MUSIC_SCRIPT_POP_MUSIC ||
		type == ScriptAction::MUSIC_RETURN_TO_MUSIC_SCRIPTING)
		return {type, {}, action.getParameter(0)->getInt() != 0, action.getParameter(1)->getInt() != 0};
	const Parameter* flag = action.getParameter(4);
	return {type, {action.getParameter(0)->getString(), flag ? flag->getString() : AsciiString(),
		action.getParameter(1)->getInt()}, action.getParameter(2)->getInt() != 0, action.getParameter(3)->getInt() != 0};
}

Bool evaluate(Condition& condition)
{
	const auto parameter = [&](Int i) { return condition.getParameter(i); };
	switch (condition.getConditionType())
	{
		case Condition::CONDITION_TRUE:
			return TRUE;
		case Condition::CONDITION_FALSE:
			return FALSE;
		case Condition::FLAG:
			return state().flags[parameter(0)->getString()] == (parameter(1)->getInt() != 0);
		case Condition::COUNTER:
			return BfmeScriptRules::compare(parameter(1)->getInt(), state().counters[parameter(0)->getString()].value, parameter(2)->getInt());
		case Condition::TIMER_EXPIRED:
		{
			const Counter& timer = state().counters[parameter(0)->getString()];
			return timer.timer && timer.value <= 0;
		}
		case Condition::PLAYER_HAS_NUMBER_UNITS_DISTANCE_FROM_OBJECT:
		{
			const auto reference = state().references.find(parameter(4)->getString());
			const Object* anchor = reference == state().references.end() ? TheScriptEngine->getUnitNamed(parameter(4)->getString()) :
				TheGameLogic->findObjectByID(reference->second);
			return evaluateRetailUnitsFarFromObject(condition, anchor);
		}
		case Condition::HAS_EVA_EVENT_PLAYED_IN_LAST_N_SECONDS:
		{
			UnsignedInt frame;
			const Real seconds = parameter(1)->getReal();
			return seconds >= 0 && RetailEva::getLastPlayed(parameter(0)->getString(), frame) &&
				TheGameLogic->getFrame() - frame <= seconds * LOGICFRAMES_PER_SECOND;
		}
		case Condition::IS_NUM_OF_UNITS_BELONGING_TO_PLAYER_NEAR_EVA_EVENT_LAST_PLAYED_LOCATION_COMPARISON_INT:
		{
			UnsignedInt frame;
			Coord3D position;
			return RetailEva::getLastPlayed(parameter(2)->getString(), frame, &position) &&
				evaluateRetailUnitsNearPosition(condition, position);
		}
		case Condition::BUILT_BY_PLAYER:
		case Condition::PLAYER_ACQUIRED_SCIENCE:
		case Condition::PLAYER_HAS_REACHED_LEVEL_CAP:
		case Condition::PLAYER_HAS_NUMBER_OBJECTS_WITH_MODELCONDITION:
		case Condition::SKIRMISH_PLAYER_FACTION:
			return TheScriptConditions->evaluateCondition(&condition);
		case Condition::PLAYER_TRIGGERED_SPECIAL_POWER:
		{
			const PlayerMaskType players = TheScriptEngine->getRetailScriptPlayers(parameter(0)->getString());
			const AsciiString& power = parameter(1)->getString();
			return std::any_of(state().specialPowers.begin(), state().specialPowers.end(), [&](const auto& event) {
				return (players & (1u << event.first)) && event.second == power;
			});
		}
		default:
			return FALSE;
	}
}

Bool matches(Script& script)
{
	for (OrCondition* clause = script.getOrCondition(); clause; clause = clause->getNextOrCondition())
	{
		Condition* condition = clause->getFirstAndCondition();
		if (!condition)
			continue;
		while (condition)
		{
			const auto& opcode = condition->getBfmeOpcode();
			if (opcode.enabled && (!opcode.supported || evaluate(*condition) == opcode.inverted))
				break;
			condition = condition->getNext();
		}
		if (!condition)
			return TRUE;
	}
	return FALSE;
}

void run(Script& script);
void walk(Script* script, ScriptGroup*& group, Int depth, Bool active);

void changeScript(const AsciiString& name, ScriptAction::ScriptActionType type)
{
	ScriptList* list = TheSidesList->getRetailMusicScripts();
	const Bool call = type == ScriptAction::CALL_SUBROUTINE;
	const Bool enable = type == ScriptAction::ENABLE_SCRIPT;
	for (ScriptGroup* group = list->getScriptGroup(); group; group = group->getNext())
	{
		if (group->getName() != name)
			continue;
		if (!call)
			group->setActive(enable);
		else if (group->isActive() && group->isSubroutine())
		{
			ScriptGroup* child = group->getNext();
			walk(group->getScript(), child, group->getBfmeDepth() + 1, TRUE);
		}
		return;
	}
	const auto find = [&](Script* script) {
		for (; script; script = script->getNext())
		{
			if (script->getName() != name)
				continue;
			if (!call)
				script->setActive(enable);
			else if (script->isSubroutine())
				run(*script);
			return TRUE;
		}
		return FALSE;
	};
	if (find(list->getScript()))
		return;
	for (ScriptGroup* group = list->getScriptGroup(); group; group = group->getNext())
		if (find(group->getScript()))
			return;
}

void runActions(ScriptAction* action)
{
	for (; action; action = action->getNext())
	{
		const auto& opcode = action->getBfmeOpcode();
		if (!opcode.enabled || !opcode.supported)
			continue;
		const auto parameter = [&](Int i) { return action->getParameter(i); };
		switch (const auto type = action->getActionType())
		{
			case ScriptAction::ENABLE_SCRIPT:
			case ScriptAction::DISABLE_SCRIPT:
			case ScriptAction::CALL_SUBROUTINE:
				changeScript(parameter(0)->getString(), type);
				break;
			case ScriptAction::SET_FLAG:
				state().flags[parameter(0)->getString()] = parameter(1)->getInt() != 0;
				break;
			case ScriptAction::SET_COUNTER:
				state().counters[parameter(0)->getString()] = {parameter(1)->getInt(), FALSE};
				break;
			case ScriptAction::INCREMENT_COUNTER:
			{
				Int& value = state().counters[parameter(0)->getString()].value;
				const auto sum = static_cast<std::int64_t>(value) + parameter(1)->getInt();
				value = static_cast<Int>(std::clamp<std::int64_t>(sum, std::numeric_limits<Int>::min(), std::numeric_limits<Int>::max()));
				break;
			}
			case ScriptAction::SET_COUNTER_TO_CLIENT_RANDOM_VALUE:
			{
				const Int lo = parameter(1)->getInt();
				const Int hi = parameter(2)->getInt();
				state().counters[parameter(0)->getString()] = {FixedClock::isEnabled() ? GameAudioRandomValue(std::min(lo, hi), std::max(lo, hi)) : GameClientRandomValue(std::min(lo, hi), std::max(lo, hi)), FALSE};
				break;
			}
			case ScriptAction::SET_MILLISECOND_TIMER:
			case ScriptAction::SET_RANDOM_MSEC_TIMER:
			{
				Real seconds = parameter(1)->getReal();
				if (type == ScriptAction::SET_RANDOM_MSEC_TIMER)
				{
					const Real end = parameter(2)->getReal();
					seconds = FixedClock::isEnabled() ? GameAudioRandomValueReal(std::min(seconds, end), std::max(seconds, end)) : GameClientRandomValueReal(std::min(seconds, end), std::max(seconds, end));
				}
				const Real frames = seconds * LOGICFRAMES_PER_SECOND;
				if (frames >= 0 && frames < static_cast<Real>(std::numeric_limits<Int>::max()))
					state().counters[parameter(0)->getString()] = {static_cast<Int>(REAL_TO_INT_CEIL(frames)), TRUE};
				break;
			}
			case ScriptAction::FIND_HOME_BASE_OF_PLAYER:
			{
				const PlayerMaskType players = TheScriptEngine->getRetailScriptPlayers(parameter(0)->getString());
				const Object* home = findRetailScriptHome(players, parameter(2)->getInt() != 0);
				state().references[parameter(1)->getString()] = home ? home->getID() : INVALID_ID;
				break;
			}
			case ScriptAction::SHOW_MILITARY_CAPTION:
				TheScriptActions->executeAction(action);
				break;
			case ScriptAction::AUDIO_POP_MUSIC:
			case ScriptAction::MUSIC_SCRIPT_POP_MUSIC:
			case ScriptAction::MUSIC_RETURN_TO_MUSIC_SCRIPTING:
			case ScriptAction::MUSIC_PLAY_TRACK_FINITE_TIMES:
			case ScriptAction::MUSIC_PLAY_TRACK_FINITE_TIMES_AND_NOTIFY:
			case ScriptAction::MUSIC_PUSH_TRACK_FINITE_TIMES_AND_NOTIFY:
			case ScriptAction::MUSIC_SCRIPT_PLAY_TRACK_FINITE_TIMES_AND_NOTIFY:
			case ScriptAction::MUSIC_SCRIPT_PUSH_TRACK_FINITE_TIMES_AND_NOTIFY:
				apply(commandFor(*action));
				break;
			default:
				break;
		}
	}
}

void run(Script& script)
{
	if (!script.isActive() || state().frame < script.getFrameToEvaluate() ||
		std::find(state().calls.begin(), state().calls.end(), &script) != state().calls.end())
		return;
	const Player* player = ThePlayerList->getLocalPlayer();
	const GameDifficulty difficulty = player ? player->getPlayerDifficulty() : TheScriptEngine->getGlobalDifficulty();
	if ((difficulty == DIFFICULTY_EASY && !script.isEasy()) ||
		(difficulty == DIFFICULTY_NORMAL && !script.isNormal()) ||
		(difficulty >= DIFFICULTY_HARD && !script.isHard()))
		return;
	if (script.getDelayEvalSeconds() > 0)
		script.setFrameToEvaluate(state().frame + script.getDelayEvalSeconds() * LOGICFRAMES_PER_SECOND);
	state().calls.push_back(&script);
	const Bool result = matches(script);
	runActions(result ? script.getAction() : script.getFalseAction());
	if (result && script.isOneShot())
		script.setActive(FALSE);
	state().calls.pop_back();
}

void walk(Script* script, ScriptGroup*& group, Int depth, Bool active)
{
	while (script || (group && group->getBfmeDepth() == depth))
	{
		if (group && group->getBfmeDepth() == depth && (!script || group->getBfmeOrder() < script->getBfmeOrder()))
		{
			ScriptGroup* current = group;
			group = group->getNext();
			walk(current->getScript(), group, depth + 1, active && current->isActive() && !current->isSubroutine());
		}
		else
		{
			if (active && !script->isSubroutine())
				run(*script);
			script = script->getNext();
		}
	}
}
}

namespace RetailMusicScripts
{
void reset()
{
	if (TheGameLogic && state().handle >= AHSV_FirstHandle)
		TheGameLogic->stopAudioHandle(state().handle);
	state().scripted.clear();
	state().general.clear();
	state().pending.clear();
	state().specialPowers.clear();
	state().flags.clear();
	state().counters.clear();
	state().references.clear();
	state().handle = AHSV_NoSound;
	state().trackStartFrame = 0;
	state().trackEndFrame = 0;
	state().trackPlaying = false;
	state().frame = -1u;
	state().restartTrack = false;
}

void xferState(Xfer* xfer)
{
	const auto track = [xfer](Track& value) { xferTrack(xfer, value); };
	xferList(xfer, state().scripted, track);
	xferList(xfer, state().general, track);
	xferList(xfer, state().pending, [xfer](MusicCommand& command) {
		Int type = command.type;
		xfer->xferInt(&type);
		command.type = static_cast<ScriptAction::ScriptActionType>(type);
		xferTrack(xfer, command.track);
		xfer->xferBool(&command.fadeOut);
		xfer->xferBool(&command.fadeIn);
	});
	xferList(xfer, state().specialPowers, [xfer](auto& event) {
		xfer->xferInt(&event.first);
		xfer->xferAsciiString(&event.second);
	});
	xferNamed(xfer, state().flags, [xfer](Bool& value) { xfer->xferBool(&value); });
	xferNamed(xfer, state().counters, [xfer](Counter& counter) {
		xfer->xferInt(&counter.value);
		xfer->xferBool(&counter.timer);
	});
	xferNamed(xfer, state().references, [xfer](ObjectID& id) { xfer->xferObjectID(&id); });
	xfer->xferUnsignedInt(&state().frame);
	if (xfer->getXferMode() == XFER_LOAD)
		state().restartTrack = currentTrack() != nullptr;
}

void enqueue(ScriptAction& action)
{
	if (activeForClient())
		state().pending.push_back(commandFor(action));
}

void recordSpecialPower(int playerIndex, const AsciiString& power)
{
	if (playerIndex >= 0 && playerIndex < MAX_PLAYER_COUNT && activeForClient())
		state().specialPowers.emplace_back(playerIndex, power);
}

bool isEvaluating()
{
	return state().evaluating;
}

void update()
{
	if (TheGameLogic->isLoadingMap() || TheGameLogic->isLoadingSave())
		return;
	if (!activeForClient() || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
	{
		state().pending.clear();
		state().specialPowers.clear();
		return;
	}
	if (state().restartTrack)
	{
		state().restartTrack = false;
		const Track* track = currentTrack();
		if (track && track->remaining > 0)
		{
			TheGameLogic->stopAudioHandle(AHSV_StopTheMusic);
			state().handle = AHSV_NoSound;
			state().trackPlaying = false;
			state().trackStartFrame = 0;
			state().trackEndFrame = 0;
			play(FALSE);
		}
	}
	if (state().trackPlaying && TheGameLogic->getFrame() >= state().trackEndFrame)
	{
		state().handle = AHSV_NoSound;
		state().trackPlaying = false;
		state().trackStartFrame = 0;
		state().trackEndFrame = 0;
		if (Track* track = currentTrack())
		{
			if (--track->remaining > 0)
				play(FALSE);
			else
				notify(*track);
		}
	}
	for (auto& event : state().pending)
		apply(std::move(event));
	state().pending.clear();
	ScriptList* list = TheSidesList->getRetailMusicScripts();
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (!list)
	{
		state().specialPowers.clear();
		return;
	}
	if (frame == state().frame && state().specialPowers.empty())
		return;
	const UnsignedInt elapsed = state().frame == -1u ? 0 : frame - state().frame;
	state().frame = frame;
	for (auto& [name, counter] : state().counters)
		if (counter.timer && counter.value >= 0)
			counter.value = elapsed > static_cast<UnsignedInt>(counter.value) ? -1 : counter.value - static_cast<Int>(elapsed);
	ScriptGroup* group = list->getScriptGroup();
	const LatchRestore<bool> evaluating(state().evaluating, true);
	walk(list->getScript(), group, 1, TRUE);
	state().specialPowers.clear();
}
}
