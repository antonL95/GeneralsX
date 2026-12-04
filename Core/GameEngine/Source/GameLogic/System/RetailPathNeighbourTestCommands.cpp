#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>
#include <string_view>
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Object.h"

namespace
{
Bool hasSuffix(std::string_view text, std::string_view suffix)
{
	return text.size() >= suffix.size() && text.substr(text.size() - suffix.size()) == suffix;
}

void setGoal(const RetailTestCommands::Context& ctx)
{
	Object* owner = ctx.requireObject();
	if (!owner || !ctx.hasPosition)
		return;
	TheAI->pathfinder()->updateGoal(owner, &ctx.position, owner->getLayer());
}

void kill(const RetailTestCommands::Context& ctx)
{
	if (Object* object = ctx.requireObject(TRUE))
		object->kill();
}

void nudge(const RetailTestCommands::Context& ctx)
{
	Object* object = ctx.requireObject();
	if (!object || !ctx.hasPosition)
		return;
	Coord3D position = *object->getPosition();
	position.x = ctx.position.x;
	position.y = ctx.position.y;
	object->setPosition(&position);
}

void probe(const RetailTestCommands::Context& ctx)
{
	Object* mover = ctx.requireObject();
	if (!mover || !ctx.hasPosition)
		return;
	const std::string_view name = ctx.argument;
	const Bool withPreviousCell = !hasSuffix(name, "-none");
	const Bool attackSearch = name.find("-attack") != std::string_view::npos;
	const Pathfinder::NeighbourCheck check =
		TheAI->pathfinder()->checkNeighbourForTest(mover, ctx.position, withPreviousCell, attackSearch);
	std::fprintf(stderr,
		"TEST path-neighbour %u %s passable=%d allies=%d moving=%d mate=%d goal=%d enemy=%d cost=%u from=%d,%d to=%d,%d radius=%d center=%d\n",
		ctx.frame, ctx.argument, static_cast<int>(check.passable), check.allies, static_cast<int>(check.allyMoving),
		static_cast<int>(check.sameHordeMoving), static_cast<int>(check.goal), static_cast<int>(check.enemy), check.cost,
		check.from.x, check.from.y, check.to.x, check.to.y, check.radius, static_cast<int>(check.center));
}
}
#endif

namespace RetailTestCommands
{
void registerRetailPathNeighbourTestCommands()
{
#if !RTS_GENERALS
	registerAction("path-goal-set", setGoal);
	registerAction("path-neighbour-probe", probe);
	registerAction("path-kill", kill);
	registerAction("path-nudge", nudge);
#endif
}
}
