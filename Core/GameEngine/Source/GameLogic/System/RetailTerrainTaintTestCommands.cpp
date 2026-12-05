#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>
#include <cstdlib>

#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

namespace
{
void paint(const RetailTestCommands::Context &ctx)
{
	if (!TheTerrainLogic || !ctx.source || !ctx.hasPosition)
		return;
	const Real radius = static_cast<Real>(std::atof(ctx.argument));
	TheTerrainLogic->paintRetailTaint(ctx.position, radius, ctx.source->getID());
	std::fprintf(stderr, "TEST taint-paint frame=%u owner=%u x=%.1f y=%.1f radius=%.1f revision=%llu\n", ctx.frame,
		static_cast<unsigned>(ctx.source->getID()), ctx.position.x, ctx.position.y, radius,
		static_cast<unsigned long long>(TheTerrainLogic->retailTaintRevision()));
}

void clear(const RetailTestCommands::Context &ctx)
{
	if (!TheTerrainLogic || !ctx.source)
		return;
	TheTerrainLogic->removeRetailTaint(ctx.source->getID());
	std::fprintf(stderr, "TEST taint-clear frame=%u owner=%u revision=%llu\n", ctx.frame,
		static_cast<unsigned>(ctx.source->getID()), static_cast<unsigned long long>(TheTerrainLogic->retailTaintRevision()));
}
}

namespace RetailTestCommands
{
void registerRetailTerrainTaintTestCommands()
{
	registerAction("taint-paint", paint);
	registerAction("taint-clear", clear);
}
}
