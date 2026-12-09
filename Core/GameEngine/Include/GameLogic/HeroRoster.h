#pragma once

#include <vector>

#include "Common/HeroRules.h"
#include "Common/Upgrade.h"

class CommandButton;
class CommandSet;
class Object;
class Player;
class PlayerTemplate;
class ThingTemplate;
class Xfer;

namespace HeroRoster
{
struct Entry
{
	const ThingTemplate *hero = nullptr;
	HeroRules::State state = HeroRules::State::Recruitable;
	Int level = 1;
	Int startingLevel = 1;
	Real experience = 0.0f;
	UpgradeMaskType upgrades;
};

struct Roster
{
	const PlayerTemplate *source = nullptr;
	Bool built = FALSE;
	std::vector<Entry> entries;
};


Int count(const Player *player);
const ThingTemplate *heroAt(const Player *player, Int index);
Int findIndex(const Player *player, const ThingTemplate *hero);
HeroRules::State stateAt(const Player *player, Int index);
Int savedLevelAt(const Player *player, Int index);

Bool isAlive(const Player *player, const ThingTemplate *hero);
Bool isQueued(const Player *player, const ThingTemplate *hero);
Bool isAliveOrQueued(const Player *player, const ThingTemplate *hero);
HeroRules::Price price(const Player *player, const ThingTemplate *hero);
HeroRules::Price revivePrice(const ThingTemplate *hero, Int level);

void recordDeath(Object *hero, HeroRules::State outcome);
Bool onHeroProduced(Object *hero);
void xferPlayer(const Player *player, Xfer *xfer);

Int reviveSlotForEntry(const CommandSet *commandSet, Int entry);
Bool buttonUpgradesMet(const CommandButton *button, const Player *player, const Object *producer);
Bool isReviveTemplateInSet(const CommandSet *commandSet, const Player *player, const Object *producer, const ThingTemplate *hero);
HeroRules::Slot slotFor(const Player *player, const Object *producer, const CommandButton *button, Int heroIndex);
}
