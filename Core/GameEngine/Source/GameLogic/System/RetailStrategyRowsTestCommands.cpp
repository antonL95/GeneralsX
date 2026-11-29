#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include "Common/Money.h"
#include "Common/Player.h"
#include "GameLogic/AISkirmishPlayer.h"
#include <cstdio>
#include <cstdlib>

namespace
{
void setFunds(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	if (!player)
		return;
	Money* money = player->getMoney();
	money->withdraw(money->countMoney(), FALSE);
	money->deposit(static_cast<UnsignedInt>(std::strtoul(ctx.argument, nullptr, 10)), FALSE, FALSE);
	std::fprintf(stderr, "TEST strategy-rows funds frame=%u player=%d money=%u\n", ctx.frame, player->getPlayerIndex(),
		money->countMoney());
}

void printStrategicEnemy(const RetailTestCommands::Context& ctx)
{
	Player* player = ctx.findPlayer();
	if (!player)
		return;
	const Player* enemy = AISkirmishPlayer::retailTargetBiasEnemy(player);
	std::fprintf(stderr, "TEST strategy-rows enemy frame=%u player=%d enemy=%d\n", ctx.frame, player->getPlayerIndex(),
		enemy ? enemy->getPlayerIndex() : -1);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailStrategyRowsTestCommands()
{
#if !RTS_GENERALS
	registerAction("strategy-rows-funds", setFunds);
	registerAction("strategy-rows-enemy", printStrategicEnemy);
#endif
}
}
