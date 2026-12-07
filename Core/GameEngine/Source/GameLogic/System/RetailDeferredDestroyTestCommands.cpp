#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include <cstdio>

namespace
{
void probe(const RetailTestCommands::Context& ctx)
{
	Object* obj = ctx.requireObject();
	if (!obj || !TheGameLogic)
		return;
	Drawable* draw = obj->getDrawable();
	if (!draw)
		return;

	Coord3D pos = *obj->getPosition();
	pos.x += 1.0f;
	obj->setPosition(&pos);

	TheGameLogic->destroyObject(obj);
	TheGameLogic->processDestroyList();

	const Bool detached = (draw->getObject() == nullptr);
	const Matrix3D mtx = *draw->getTransformMatrix();
	std::fprintf(stderr, "TEST deferred-destroy frame=%u detached=%d x=%.1f\n",
		ctx.frame, detached ? 1 : 0, mtx.Get_Translation().X);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailDeferredDestroyTestCommands()
{
#if !RTS_GENERALS
	registerAction("deferred-destroy-probe", probe);
#endif
}
}
