#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "Common/ActionManager.h"
#include "Common/BuildAssistant.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/CommandButtonRules.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SlaughterHordeContain.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

namespace
{
struct SpellbookRecord
{
	std::string power;
	std::string result;
	UnsignedInt cooldown = 0;
	std::string reason;
};

struct CooldownRecord
{
	std::string hero;
	std::string button;
	UnsignedInt cooldown = 0;
};

std::string s_spellbookSceneId;
Int s_spellbookPlayerIndex = -1;
std::vector<SpellbookRecord> s_spellbookRecords;

std::string s_cooldownSceneId;
Int s_cooldownPlayerIndex = -1;
std::vector<CooldownRecord> s_cooldownRecords;

const char* measuredRowsPath()
{
	const char* path = std::getenv("GENERALSX_MEASURED_ROWS");
	return (path && *path) ? path : nullptr;
}

void clearHeroState()
{
	s_spellbookSceneId.clear();
	s_spellbookPlayerIndex = -1;
	s_spellbookRecords.clear();
	s_cooldownSceneId.clear();
	s_cooldownPlayerIndex = -1;
	s_cooldownRecords.clear();
}

const CommandButton* findButtonOnObject(const Object* obj, const char* buttonName)
{
	if (!obj || !buttonName || !*buttonName || !TheControlBar)
		return nullptr;
	const CommandSet* set = TheControlBar->findCommandSet(obj->getCommandSetString());
	for (Int slot = 0; set && slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
	{
		const CommandButton* btn = set->getCommandButton(slot);
		if (btn && btn->getName().compareNoCase(buttonName) == 0)
			return btn;
	}
	return TheControlBar->findCommandButton(buttonName);
}

const CommandButton* findSpellButton(const Object* book, const SpecialPowerTemplate* power)
{
	if (!book || !power || !TheControlBar)
		return nullptr;
	const CommandSet* set = TheControlBar->findCommandSet(book->getCommandSetString());
	for (Int slot = 0; set && slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
	{
		const CommandButton* btn = set->getCommandButton(slot);
		if (btn && btn->getSpecialPowerTemplate() == power)
			return btn;
	}
	return nullptr;
}

Object* findLivingByTemplate(const Player* player, const char* templateName)
{
	if (!TheGameLogic || !player || !templateName || !*templateName)
		return nullptr;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->getControllingPlayer() != player || !obj->getTemplate())
			continue;
		if (obj->getTemplate()->getName().compareNoCase(templateName) == 0)
			return obj;
	}
	return nullptr;
}

bool parseXY(const char* text, Coord3D& out)
{
	if (!text || !*text)
		return false;
	Real x = 0.0f;
	Real y = 0.0f;
	if (std::sscanf(text, "%f,%f", &x, &y) != 2)
		return false;
	out.x = x;
	out.y = y;
	out.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(x, y) : 0.0f;
	return true;
}

void levelsReportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	if (!path || !TheGameLogic || !ctx.player)
		return;
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : "levels";
	FILE* out = std::fopen(path, "a");
	if (!out)
		return;

	std::set<std::string> seen;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->getControllingPlayer() != ctx.player || !obj->getTemplate())
			continue;
		const std::string tmpl = obj->getTemplate()->getName().str();
		if (!seen.insert(tmpl).second)
			continue;
		const ExperienceTracker* xp = obj->getExperienceTracker();
		const BodyModuleInterface* body = obj->getBodyModule();
		const Int rank = xp ? xp->getRank() : 1;
		const Real retailXp = xp ? xp->getRetailExperience() : 0.0f;
		const Real maxHealth = body ? body->getMaxHealth() : 0.0f;
		std::fprintf(out, "%s\tlevels\t%s\tlevel_display\t%d\n", sid.c_str(), tmpl.c_str(), rank);
		std::fprintf(out, "%s\tlevels\t%s\txp\t%.4f\n", sid.c_str(), tmpl.c_str(), retailXp);
		std::fprintf(out, "%s\tlevels\t%s\tmaxhealth\t%.4f\n", sid.c_str(), tmpl.c_str(), maxHealth);
	}
	std::fclose(out);
}

void spellbookWatchCommand(const RetailTestCommands::Context& ctx)
{
	s_spellbookSceneId = (ctx.argument && *ctx.argument) ? ctx.argument : "spellbook";
	s_spellbookPlayerIndex = ctx.player ? ctx.player->getPlayerIndex() : -1;
	s_spellbookRecords.clear();
}

void spellbookCastCommand(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player || !ctx.targetName || !*ctx.targetName || !TheSpecialPowerStore)
		return;
	SpellbookRecord rec;
	rec.power = ctx.targetName;
	Object* book = ctx.player->getRetailSpellBook();
	const SpecialPowerTemplate* power = TheSpecialPowerStore->findSpecialPowerTemplate(ctx.targetName);
	SpecialPowerModuleInterface* mod = (book && power) ? book->getSpecialPowerModule(power) : nullptr;
	if (!book || !power || !mod)
	{
		rec.result = "rejected";
		rec.reason = "retail rejected the special power or its target";
		s_spellbookRecords.push_back(std::move(rec));
		return;
	}

	const CommandButton* btn = findSpellButton(book, power);
	const UnsignedInt options = btn ? btn->getOptions() : 0;
	const UnsignedInt readyBefore = mod->getReadyFrame();
	const std::string arg = ctx.argument ? ctx.argument : "";

	if (readyBefore > ctx.frame)
	{
		rec.result = "rejected";
		rec.reason = "special power is recharging";
		s_spellbookRecords.push_back(std::move(rec));
		return;
	}

	Bool allowed = FALSE;
	if (arg == "none" || arg.empty())
	{
		Coord3D origin = *book->getPosition();
		allowed = btn ? btn->canCastRetailSpell(book, nullptr, &origin) :
			(TheActionManager && TheActionManager->canDoSpecialPower(book, power, CMD_FROM_PLAYER, options));
		if (allowed)
			book->doSpecialPower(power, options);
	}
	else if (arg.rfind("own:", 0) == 0)
	{
		Object* ownObj = findLivingByTemplate(ctx.player, arg.c_str() + 4);
		if (!ownObj)
		{
			rec.result = "rejected";
			rec.reason = "no required object within the special power radius";
			s_spellbookRecords.push_back(std::move(rec));
			return;
		}
		Coord3D pt = *ownObj->getPosition();
		if (BitIsSet(options, COMMAND_OPTION_NEED_OBJECT_TARGET))
		{
			allowed = btn ? btn->canCastRetailSpell(book, ownObj, &pt) :
				(TheActionManager && TheActionManager->canDoSpecialPowerAtObject(book, ownObj, CMD_FROM_PLAYER, power, options));
			if (allowed)
				book->doSpecialPowerAtObject(power, ownObj, options);
		}
		else
		{
			allowed = btn ? btn->canCastRetailSpell(book, nullptr, &pt) :
				(TheActionManager && TheActionManager->canDoSpecialPowerAtLocation(book, &pt, CMD_FROM_PLAYER, power, nullptr, options));
			if (allowed)
				book->doSpecialPowerAtLocation(power, &pt, INVALID_ANGLE, options);
		}
	}
	else if (arg.rfind("pos:", 0) == 0)
	{
		Coord3D pt = {150.0f, 1230.0f, 0.0f};
		parseXY(arg.c_str() + 4, pt);
		allowed = btn ? btn->canCastRetailSpell(book, nullptr, &pt) :
			(TheActionManager && TheActionManager->canDoSpecialPowerAtLocation(book, &pt, CMD_FROM_PLAYER, power, nullptr, options));
		if (allowed)
			book->doSpecialPowerAtLocation(power, &pt, INVALID_ANGLE, options);
	}

	const UnsignedInt readyAfter = mod->getReadyFrame();
	if (allowed && (readyAfter > readyBefore || readyAfter > ctx.frame))
	{
		rec.result = "ok";
		rec.cooldown = readyAfter > ctx.frame ? readyAfter - ctx.frame : 0;
	}
	else if (allowed)
	{
		rec.result = "ok";
		rec.cooldown = 0;
	}
	else
	{
		rec.result = "rejected";
		rec.reason = "retail rejected the special power or its target";
	}
	s_spellbookRecords.push_back(std::move(rec));
}

void spellbookReportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	if (!path)
		return;
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : s_spellbookSceneId;
	FILE* out = std::fopen(path, "a");
	if (!out)
		return;
	for (const auto& rec : s_spellbookRecords)
	{
		std::fprintf(out, "%s\tspellbook\t%s\tresult\t%s\n", sid.c_str(), rec.power.c_str(), rec.result.c_str());
		if (rec.result == "ok")
			std::fprintf(out, "%s\tspellbook\t%s\tcooldown\t%u\n", sid.c_str(), rec.power.c_str(), rec.cooldown);
		else if (!rec.reason.empty())
			std::fprintf(out, "%s\tspellbook\t%s\trejection_reason\t%s\n", sid.c_str(), rec.power.c_str(), rec.reason.c_str());
	}
	std::fclose(out);
}

void cooldownWatchCommand(const RetailTestCommands::Context& ctx)
{
	s_cooldownSceneId = (ctx.argument && *ctx.argument) ? ctx.argument : "cooldowns";
	s_cooldownPlayerIndex = ctx.player ? ctx.player->getPlayerIndex() : -1;
	s_cooldownRecords.clear();
}

void cooldownPressCommand(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player || !ctx.targetName || !*ctx.targetName || !ctx.argument || !*ctx.argument)
		return;
	std::string rawArg = ctx.argument;
	std::string buttonName = rawArg;
	std::string worldSpec;
	const std::size_t atPos = rawArg.find("@world:");
	if (atPos != std::string::npos)
	{
		buttonName = rawArg.substr(0, atPos);
		worldSpec = rawArg.substr(atPos + 7);
	}

	CooldownRecord rec;
	rec.hero = ctx.targetName;
	rec.button = buttonName;
	rec.cooldown = 0;

	Object* hero = findLivingByTemplate(ctx.player, ctx.targetName);
	if (!hero)
	{
		s_cooldownRecords.push_back(std::move(rec));
		return;
	}

	const CommandButton* btn = findButtonOnObject(hero, buttonName.c_str());
	const SpecialPowerTemplate* power = btn ? btn->getSpecialPowerTemplate() : nullptr;
	SpecialPowerModuleInterface* mod = power ? hero->getSpecialPowerModule(power) : nullptr;
	if (!btn || !power || !mod)
	{
		s_cooldownRecords.push_back(std::move(rec));
		return;
	}

	const UnsignedInt options = btn->getOptions();
	if (!worldSpec.empty() || BitIsSet(options, NEED_TARGET_POS))
	{
		Coord3D pt = *hero->getPosition();
		if (!worldSpec.empty())
			parseXY(worldSpec.c_str(), pt);
		else
		{
			pt.x += 30.0f;
			if (TheTerrainLogic)
				pt.z = TheTerrainLogic->getGroundHeight(pt.x, pt.y);
		}
		if (TheActionManager && TheActionManager->canDoSpecialPowerAtLocation(hero, &pt, CMD_FROM_PLAYER, power, nullptr, options))
			hero->doSpecialPowerAtLocation(power, &pt, INVALID_ANGLE, options);
	}
	else if (BitIsSet(options, COMMAND_OPTION_NEED_OBJECT_TARGET))
	{
		if (TheActionManager && TheActionManager->canDoSpecialPowerAtObject(hero, hero, CMD_FROM_PLAYER, power, options))
			hero->doSpecialPowerAtObject(power, hero, options);
	}
	else
	{
		if (TheActionManager && TheActionManager->canDoSpecialPower(hero, power, CMD_FROM_PLAYER, options))
			hero->doSpecialPower(power, options);
	}

	const UnsignedInt readyAfter = mod->getReadyFrame();
	rec.cooldown = readyAfter > ctx.frame ? readyAfter - ctx.frame : 0;
	s_cooldownRecords.push_back(std::move(rec));
}

void cooldownReportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	if (!path)
		return;
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : s_cooldownSceneId;
	FILE* out = std::fopen(path, "a");
	if (!out)
		return;
	for (const auto& rec : s_cooldownRecords)
	{
		std::fprintf(out, "%s\tcooldowns\t%s:%s\tcooldown\t%u\n",
			sid.c_str(), rec.hero.c_str(), rec.button.c_str(), rec.cooldown);
	}
	std::fclose(out);
}

struct RingRecord
{
	UnsignedInt seen = 0;
	UnsignedInt attached = 0;
	UnsignedInt removed = 0;
	UnsignedInt necromancer = 0;
	UnsignedInt playerRing = 0;
	UnsignedInt citadelRing = 0;
	std::string commandSet;
	Bool entered = FALSE;
	UnsignedInt queued = 0;
	UnsignedInt spawned = 0;
	Int money = 0;
	Int cost = 0;
	std::string spawnPlayerRing;
	std::string spawnCitadelRing;
	UnsignedInt killed = 0;
	Coord3D killedAt = {0.0f, 0.0f, 0.0f};
	UnsignedInt dropped = 0;
	Coord3D droppedAt = {0.0f, 0.0f, 0.0f};
	std::string deathNecromancer;
	std::string deathPlayerRing;
	std::string deathCitadelRing;
	std::string deathBuildable;
};

struct ExitRecord
{
	ObjectID horde = INVALID_ID;
	ObjectID second = INVALID_ID;
	UnsignedInt appeared = 0;
	UnsignedInt secondAppeared = 0;
	UnsignedInt walked = 0;
	UnsignedInt arrived = 0;
	Real heading = 0.0f;
	Coord3D first = {0.0f, 0.0f, 0.0f};
	Coord3D start = {0.0f, 0.0f, 0.0f};
	Coord3D last = {0.0f, 0.0f, 0.0f};
};

struct BarrelRecord
{
	UnsignedInt lastShot = 0;
	std::vector<Int> counters;
	std::size_t healedAt = 0;
	Bool healed = FALSE;
	Real startHealth = 0.0f;
	Bool regenerated = FALSE;
};

RingRecord s_ring;
ExitRecord s_exit;
BarrelRecord s_barrel;

const char* yesNo(Bool value)
{
	return value ? "yes" : "no";
}

const UpgradeTemplate* findUpgradeNamed(const char* name)
{
	return TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(name) : nullptr;
}

Bool playerHas(const Player* player, const char* name)
{
	const UpgradeTemplate* upgrade = findUpgradeNamed(name);
	return upgrade && player->hasUpgradeComplete(upgrade);
}

Bool objectHas(const Object* object, const char* name)
{
	const UpgradeTemplate* upgrade = findUpgradeNamed(name);
	return object && upgrade && object->hasUpgrade(upgrade);
}

Object* findDroppedRing()
{
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (!obj->isDestroyed() && !obj->isEffectivelyDead() && obj->getTemplate()
			&& obj->getTemplate()->getName().compareNoCase("TheDroppedRing") == 0)
			return obj;
	return nullptr;
}

Bool canMakeHero(Object* producer, const char* heroName)
{
	const ThingTemplate* hero = TheThingFactory ? TheThingFactory->findTemplate(heroName, FALSE) : nullptr;
	return producer && hero && TheBuildAssistant && TheBuildAssistant->canMakeUnit(producer, hero) == CANMAKE_OK;
}

void ringWatchCommand(const RetailTestCommands::Context&)
{
	s_ring = RingRecord();
}

void ringProbeCommand(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player || !TheGameLogic)
		return;
	const Object* carrier = findLivingByTemplate(ctx.player, ctx.targetName);
	const Object* citadel = findLivingByTemplate(ctx.player, ctx.argument);
	const Object* ring = findDroppedRing();
	if (carrier && !s_ring.seen)
		s_ring.seen = ctx.frame;
	if (s_ring.seen && !s_ring.killed)
	{
		const auto* attachment = ring
			? static_cast<const AttachUpdate*>(ring->findUpdateModule(NAMEKEY("AttachUpdate"))) : nullptr;
		if (attachment && attachment->getParentID() != INVALID_ID && !s_ring.attached)
			s_ring.attached = ctx.frame;
		if (!ring && !s_ring.removed)
			s_ring.removed = ctx.frame;
		if (!s_ring.necromancer && playerHas(ctx.player, "Upgrade_NecromancerRingHero"))
			s_ring.necromancer = ctx.frame;
		if (!s_ring.playerRing && playerHas(ctx.player, "Upgrade_RingHero"))
			s_ring.playerRing = ctx.frame;
		if (!s_ring.citadelRing && objectHas(citadel, "Upgrade_FortressRingHero"))
			s_ring.citadelRing = ctx.frame;
		if (s_ring.removed && carrier && s_ring.commandSet.empty())
			s_ring.commandSet = carrier->getCommandSetString().str();
	}
	if (s_ring.killed && ring && !s_ring.dropped)
	{
		s_ring.dropped = ctx.frame;
		s_ring.droppedAt = *ring->getPosition();
	}
}

void ringEnterCommand(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player || !TheMessageStream)
		return;
	Object* carrier = findLivingByTemplate(ctx.player, ctx.targetName);
	Object* citadel = findLivingByTemplate(ctx.player, ctx.argument);
	if (!carrier || !citadel)
		return;
	const PlayerIndex player = ctx.player->getPlayerIndex();
	GameMessage* select = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
	select->friend_setPlayerIndex(player);
	select->appendBooleanArgument(TRUE);
	select->appendObjectIDArgument(carrier->getID());
	GameMessage* enter = TheMessageStream->appendMessage(GameMessage::MSG_ENTER);
	enter->friend_setPlayerIndex(player);
	enter->appendObjectIDArgument(INVALID_ID);
	enter->appendObjectIDArgument(citadel->getID());
	s_ring.entered = TRUE;
}

void ringQueueCommand(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player || !TheMessageStream || !TheThingFactory)
		return;
	const Object* hero = findLivingByTemplate(ctx.player, ctx.targetName);
	Object* citadel = findLivingByTemplate(ctx.player, ctx.argument);
	if (s_ring.queued)
	{
		const Int money = static_cast<Int>(ctx.player->getMoney()->countMoney());
		if (!s_ring.cost && money < s_ring.money)
			s_ring.cost = s_ring.money - money;
		if (hero && !s_ring.spawned)
		{
			s_ring.spawned = ctx.frame;
			s_ring.spawnPlayerRing = yesNo(playerHas(ctx.player, "Upgrade_RingHero"));
			s_ring.spawnCitadelRing = yesNo(objectHas(citadel, "Upgrade_FortressRingHero"));
		}
		return;
	}
	ProductionUpdateInterface* production = citadel ? citadel->getProductionUpdateInterface() : nullptr;
	if (!production || !canMakeHero(citadel, ctx.targetName))
		return;
	const PlayerIndex player = ctx.player->getPlayerIndex();
	GameMessage* select = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
	select->friend_setPlayerIndex(player);
	select->appendBooleanArgument(TRUE);
	select->appendObjectIDArgument(citadel->getID());
	GameMessage* queue = TheMessageStream->appendMessage(GameMessage::MSG_QUEUE_UNIT_CREATE);
	queue->friend_setPlayerIndex(player);
	queue->appendIntegerArgument(TheThingFactory->findTemplate(ctx.targetName, FALSE)->getTemplateID());
	queue->appendIntegerArgument(production->requestUniqueUnitID());
	s_ring.queued = ctx.frame;
	s_ring.money = static_cast<Int>(ctx.player->getMoney()->countMoney());
}

void ringKillCommand(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player || s_ring.killed || (s_ring.queued && (!s_ring.spawned || ctx.frame < s_ring.spawned + 20)))
		return;
	Object* hero = findLivingByTemplate(ctx.player, ctx.targetName);
	if (!hero)
		return;
	s_ring.killed = ctx.frame;
	s_ring.killedAt = *hero->getPosition();
	hero->kill();
}

void ringAfterDeathCommand(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player || !s_ring.killed || !s_ring.deathNecromancer.empty() || ctx.frame < s_ring.killed + 50)
		return;
	Object* citadel = findLivingByTemplate(ctx.player, ctx.argument);
	s_ring.deathNecromancer = yesNo(playerHas(ctx.player, "Upgrade_NecromancerRingHero"));
	s_ring.deathPlayerRing = yesNo(playerHas(ctx.player, "Upgrade_RingHero"));
	s_ring.deathCitadelRing = yesNo(objectHas(citadel, "Upgrade_FortressRingHero"));
	s_ring.deathBuildable = yesNo(canMakeHero(citadel, ctx.targetName));
}

void ringReportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	if (!path || !ctx.targetName || !*ctx.targetName)
		return;
	FILE* out = std::fopen(path, "a");
	if (!out)
		return;
	const char* sid = ctx.argument;
	const auto text = [&](const char* field, const std::string& value) {
		std::fprintf(out, "%s\tring\t%s\t%s\t%s\n", sid, ctx.targetName, field, value.empty() ? "-" : value.c_str());
	};
	const auto frames = [&](const char* field, UnsignedInt from, UnsignedInt to) {
		text(field, from && to ? std::to_string(static_cast<Int>(to) - static_cast<Int>(from)) : std::string());
	};
	text("attached", yesNo(s_ring.attached != 0));
	frames("attach_frames", s_ring.seen, s_ring.attached);
	text("ring_removed", yesNo(s_ring.removed != 0));
	frames("remove_frames", s_ring.seen, s_ring.removed);
	text("necromancer_upgrade", yesNo(s_ring.necromancer != 0));
	text("player_ring_upgrade", yesNo(s_ring.playerRing != 0));
	text("citadel_ring_upgrade", yesNo(s_ring.citadelRing != 0));
	frames("upgrade_after_removal", s_ring.removed, s_ring.playerRing);
	text("command_set", s_ring.commandSet);
	text("hero_buildable", yesNo(s_ring.queued != 0));
	text("hero_cost", s_ring.cost ? std::to_string(s_ring.cost) : std::string());
	frames("hero_build_frames", s_ring.queued, s_ring.spawned);
	text("player_ring_after_spawn", s_ring.spawnPlayerRing);
	text("citadel_ring_after_spawn", s_ring.spawnCitadelRing);
	text("ring_dropped", yesNo(s_ring.dropped != 0));
	frames("drop_frames", s_ring.killed, s_ring.dropped);
	if (s_ring.dropped)
	{
		const Real dx = s_ring.droppedAt.x - s_ring.killedAt.x;
		const Real dy = s_ring.droppedAt.y - s_ring.killedAt.y;
		text("drop_distance", std::to_string(std::sqrt(dx * dx + dy * dy)));
	}
	text("necromancer_after_death", s_ring.deathNecromancer);
	text("player_ring_after_death", s_ring.deathPlayerRing);
	text("citadel_ring_after_death", s_ring.deathCitadelRing);
	text("buildable_after_death", s_ring.deathBuildable);
	std::fclose(out);
}

void exitWatchCommand(const RetailTestCommands::Context&)
{
	s_exit = ExitRecord();
}

void exitProbeCommand(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player || !TheGameLogic)
		return;
	const Object* building = findLivingByTemplate(ctx.player, ctx.targetName);
	if (!building)
		return;
	std::vector<Object*> hordes;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (!obj->isEffectivelyDead() && obj->getControllingPlayer() == ctx.player && HordeContain::get(obj)
			&& (obj->getID() == s_exit.horde || obj->getID() == s_exit.second
				|| (std::fabs(obj->getPosition()->x - building->getPosition()->x) < 100.0f
					&& std::fabs(obj->getPosition()->y - building->getPosition()->y) < 100.0f)))
			hordes.push_back(obj);
	std::sort(hordes.begin(), hordes.end(), [](const Object* a, const Object* b) { return a->getID() < b->getID(); });
	if (!hordes.empty() && s_exit.horde == INVALID_ID)
	{
		const Object* horde = hordes.front();
		s_exit.horde = horde->getID();
		s_exit.appeared = ctx.frame;
		s_exit.heading = horde->getOrientation();
		s_exit.start = *building->getPosition();
		s_exit.first = *horde->getPosition();
		s_exit.last = s_exit.first;
	}
	if (hordes.size() > 1 && s_exit.second == INVALID_ID)
	{
		s_exit.second = hordes[1]->getID();
		s_exit.secondAppeared = ctx.frame;
	}
	const Object* horde = TheGameLogic->findObjectByID(s_exit.horde);
	if (!horde)
		return;
	const Coord3D position = *horde->getPosition();
	if (std::fabs(position.x - s_exit.last.x) > 0.01f || std::fabs(position.y - s_exit.last.y) > 0.01f)
	{
		if (!s_exit.walked)
			s_exit.walked = ctx.frame;
		s_exit.arrived = ctx.frame;
		s_exit.last = position;
	}
}

void exitReportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	if (!path || s_exit.horde == INVALID_ID)
		return;
	FILE* out = std::fopen(path, "a");
	if (!out)
		return;
	const auto number = [&](const char* field, Real value) {
		std::fprintf(out, "%s\tproduction-exit\t%s\t%s\t%.4f\n", ctx.argument, ctx.targetName, field, value);
	};
	number("appear_frame", static_cast<Real>(s_exit.appeared));
	number("appear_dx", s_exit.first.x - s_exit.start.x);
	number("appear_dy", s_exit.first.y - s_exit.start.y);
	number("appear_heading", s_exit.heading * 180.0f / PI);
	if (s_exit.walked)
	{
		number("walk_frame", static_cast<Real>(s_exit.walked));
		number("arrive_frame", static_cast<Real>(s_exit.arrived));
		number("end_dx", s_exit.last.x - s_exit.start.x);
		number("end_dy", s_exit.last.y - s_exit.start.y);
	}
	if (s_exit.second != INVALID_ID)
		number("second_appear_frame", static_cast<Real>(s_exit.secondAppeared));
	std::fclose(out);
}

void barrelWatchCommand(const RetailTestCommands::Context&)
{
	s_barrel = BarrelRecord();
}

void barrelOrderCommand(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player || !TheGameLogic)
		return;
	Object* tower = findLivingByTemplate(ctx.player, ctx.targetName);
	AIUpdateInterface* ai = tower ? tower->getAIUpdateInterface() : nullptr;
	if (!ai)
		return;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (!obj->isEffectivelyDead() && obj->getControllingPlayer() != ctx.player && obj->getTemplate()
			&& obj->getTemplate()->getName().compareNoCase(ctx.argument) == 0)
		{
			ai->aiAttackObject(obj, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER);
			return;
		}
}

void barrelProbeCommand(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player)
		return;
	const Object* tower = findLivingByTemplate(ctx.player, ctx.targetName);
	if (tower && tower->getBodyModule() && !s_barrel.healed)
	{
		const Real health = tower->getBodyModule()->getHealth();
		if (s_barrel.startHealth == 0.0f)
			s_barrel.startHealth = health;
		else if (health > s_barrel.startHealth)
			s_barrel.regenerated = TRUE;
	}
	const Weapon* weapon = tower ? tower->getCurrentWeapon() : nullptr;
	if (!weapon || weapon->getLastShotFrame() == s_barrel.lastShot)
		return;
	s_barrel.lastShot = weapon->getLastShotFrame();
	s_barrel.counters.push_back(weapon->getCurBarrel());
}

void barrelHealCommand(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player || s_barrel.healed || s_barrel.counters.empty() || s_barrel.counters.back() != 3)
		return;
	Object* tower = findLivingByTemplate(ctx.player, ctx.targetName);
	if (!tower)
		return;
	tower->attemptHealing(static_cast<Real>(std::atof(ctx.argument)), tower);
	s_barrel.healed = TRUE;
	s_barrel.healedAt = s_barrel.counters.size();
}

void barrelReportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	if (!path || s_barrel.counters.empty())
		return;
	FILE* out = std::fopen(path, "a");
	if (!out)
		return;
	std::string first;
	std::string wraps;
	Int previousWrap = 0;
	for (std::size_t i = 0; i < s_barrel.counters.size(); ++i)
	{
		const Int counter = s_barrel.counters[i];
		if (i < 12)
			first += (first.empty() ? "" : ";") + std::to_string(counter);
		if (i > 0 && counter == 1 && s_barrel.counters[i - 1] != previousWrap)
		{
			previousWrap = s_barrel.counters[i - 1];
			wraps += (wraps.empty() ? "" : ";") + std::to_string(previousWrap);
		}
	}
	std::fprintf(out, "%s\tbarrel\t%s\tfirst_shots\t%s\n", ctx.argument, ctx.targetName, first.c_str());
	std::fprintf(out, "%s\tbarrel\t%s\twraps\t%s\n", ctx.argument, ctx.targetName, wraps.empty() ? "-" : wraps.c_str());
	if (s_barrel.healed)
	{
		std::string after;
		for (std::size_t i = s_barrel.healedAt; i < s_barrel.counters.size() && i < s_barrel.healedAt + 4; ++i)
			after += (after.empty() ? "" : ";") + std::to_string(s_barrel.counters[i]);
		std::fprintf(out, "%s\tbarrel\t%s\tafter_swap\t%s\n", ctx.argument, ctx.targetName, after.c_str());
	}
	std::fprintf(out, "%s\tbarrel\t%s\tregenerates\t%s\n", ctx.argument, ctx.targetName, yesNo(s_barrel.regenerated));
	std::fclose(out);
}
}

namespace RetailTestCommands
{
void resetMeasuredHeroWatch()
{
	clearHeroState();
}

void registerRetailMeasuredHeroTestCommands()
{
	registerAction("measured-levels", levelsReportCommand);
	registerAction("measured-spellbook-watch", spellbookWatchCommand);
	registerAction("measured-spellbook-cast", spellbookCastCommand);
	registerAction("measured-spellbook-report", spellbookReportCommand);
	registerAction("measured-cooldown-watch", cooldownWatchCommand);
	registerAction("measured-cooldown-press", cooldownPressCommand);
	registerAction("measured-cooldown-report", cooldownReportCommand);
	registerAction("measured-ring-watch", ringWatchCommand);
	registerAction("measured-ring-probe", ringProbeCommand);
	registerAction("measured-ring-enter", ringEnterCommand);
	registerAction("measured-ring-queue", ringQueueCommand);
	registerAction("measured-ring-kill", ringKillCommand);
	registerAction("measured-ring-after-death", ringAfterDeathCommand);
	registerAction("measured-ring-report", ringReportCommand);
	registerAction("measured-exit-watch", exitWatchCommand);
	registerAction("measured-exit-probe", exitProbeCommand);
	registerAction("measured-exit-report", exitReportCommand);
	registerAction("measured-barrel-watch", barrelWatchCommand);
	registerAction("measured-barrel-order", barrelOrderCommand);
	registerAction("measured-barrel-probe", barrelProbeCommand);
	registerAction("measured-barrel-heal", barrelHealCommand);
	registerAction("measured-barrel-report", barrelReportCommand);
}
}
