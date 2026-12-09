#pragma once

#include <map>
#include <utility>
#include <vector>

#include "Common/AsciiString.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/GameAudio.h"
#include "Common/GameType.h"
#include "GameLogic/Scripts.h"

class Xfer;

namespace RetailMusicScripts
{
struct Track
{
	AsciiString name;
	AsciiString flag;
	Int remaining;
};

struct MusicCommand
{
	ScriptAction::ScriptActionType type;
	Track track;
	Bool fadeOut;
	Bool fadeIn;
};

struct Counter
{
	Int value = 0;
	Bool timer = FALSE;
};

struct State
{
	std::vector<Track> scripted;
	std::vector<Track> general;
	std::vector<MusicCommand> pending;
	std::vector<std::pair<Int, AsciiString>> specialPowers;
	std::map<AsciiString, Bool> flags;
	std::map<AsciiString, Counter> counters;
	std::map<AsciiString, ObjectID> references;
	std::vector<const Script*> calls;
	AudioHandle handle = AHSV_NoSound;
	UnsignedInt trackStartFrame = 0;
	UnsignedInt trackEndFrame = 0;
	bool trackPlaying = false;
	UnsignedInt frame = -1u;
	bool evaluating = false;
	bool restartTrack = false;
};

void reset();
void update();
void xferState(Xfer* xfer);
void enqueue(ScriptAction& action);
void recordSpecialPower(int playerIndex, const AsciiString& power);
bool isEvaluating();
bool isActive();
}
