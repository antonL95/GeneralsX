#include "PreRTS.h"

#include "Common/GameAudio.h"
#include "GameLogic/LogicEvents.h"

void LogicEventPlayer::play(const LogicEvent& event)
{
	switch (event.kind)
	{
		case LogicEvent::Kind::Sound:
			TheAudio->addAudioEvent(&event.sound);
			break;
	}
}
