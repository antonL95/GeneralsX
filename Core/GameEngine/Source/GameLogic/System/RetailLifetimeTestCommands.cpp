#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>
#include <memory>

#include "Common/GameAudio.h"
#include "Common/Player.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LuaLogicBindings.h"
#include "GameLogic/LuaState.h"
#include "GameLogic/Object.h"

namespace
{
void particlesSave(const RetailTestCommands::Context& ctx)
{
	if (!TheParticleSystemManager)
		return;
	const ParticleSystemTemplate* master = TheParticleSystemManager->findTemplate(AsciiString(ctx.argument));
	if (!master)
	{
		std::fprintf(stderr, "TEST lifetime particles-save template=none\n");
		return;
	}
	ParticleSystem* system = TheParticleSystemManager->createParticleSystem(master);
	ParticleSystem* slave = system ? system->getSlave() : nullptr;
	if (slave)
		slave->destroy();
	std::fprintf(stderr, "TEST lifetime particles-save master=%d slave=%d\n", system ? 1 : 0, slave ? 1 : 0);
}

void particlesProbe(const RetailTestCommands::Context& ctx)
{
	if (!TheParticleSystemManager)
		return;
	Int systems = 0;
	Int slaveMaster = 0;
	for (Int index = 1; index < 4096; ++index)
	{
		ParticleSystem* system = TheParticleSystemManager->findParticleSystem(static_cast<ParticleSystemID>(index));
		if (!system)
			continue;
		++systems;
		const ParticleSystem* slave = system->getSlave();
		if (slave && slave->isDestroyed())
			++slaveMaster;
	}
	std::fprintf(stderr, "TEST lifetime particles-probe frame=%u systems=%d slave-master=%d\n", ctx.frame, systems, slaveMaster);
}

DrawableID s_ambientDrawable = INVALID_DRAWABLE_ID;
AudioHandle s_ambientHandle = AHSV_NoSound;

void ambientArm(const RetailTestCommands::Context& ctx)
{
	s_ambientDrawable = INVALID_DRAWABLE_ID;
	s_ambientHandle = AHSV_NoSound;
	if (TheAudio)
	{
		TheAudio->setTraceEnabled(TRUE);
		TheAudio->setHeadlessVirtualPlayback(TRUE);
	}
	if (TheTacticalView && ctx.hasPosition)
	{
		const Coord3D spot = ctx.groundLocation();
		TheTacticalView->lookAt(&spot);
	}
}

void ambientDestroy(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject(true);
	Drawable* drawable = source ? source->getDrawable() : nullptr;
	if (drawable && TheAudio)
	{
		TheAudio->setListenerPosition(source->getPosition(), source->getPosition());
		drawable->startAmbientSound();
	}
	const AudioEventRTS* ambient = drawable ? drawable->getAmbientSound() : nullptr;
	if (!ambient || !TheAudio)
	{
		std::fprintf(stderr, "TEST lifetime ambient armed=0 drawable=%d ambient=%d\n", drawable ? 1 : 0, ambient ? 1 : 0);
		return;
	}
	s_ambientDrawable = drawable->getID();
	s_ambientHandle = const_cast<AudioEventRTS*>(ambient)->getPlayingHandle();
	std::fprintf(stderr, "TEST lifetime ambient armed=%d handle=%u event=%s\n",
		TheAudio->isCurrentlyPlaying(s_ambientHandle) ? 1 : 0, s_ambientHandle, ambient->getEventName().str());
	TheGameLogic->destroyObject(source);
}

void ambientProbe(const RetailTestCommands::Context& ctx)
{
	if (!TheGameClient || !TheAudio)
		return;
	std::fprintf(stderr, "TEST lifetime ambient frame=%u drawable=%d playing=%d\n", ctx.frame,
		TheGameClient->findDrawableByID(s_ambientDrawable) ? 1 : 0, TheAudio->isCurrentlyPlaying(s_ambientHandle) ? 1 : 0);
}

int pushHandle(lua_State* state, void* data)
{
	pushLuaObject(state, static_cast<const Object*>(data));
	return 1;
}

std::unique_ptr<LuaState> s_lua;

void luaKeep(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject(true);
	if (!source)
		return;
	s_lua = std::make_unique<LuaState>();
	bindLogicLua(*s_lua);
	s_lua->load("function keep(o) held = o end function check() print(\"TEST lifetime lua result=\" .. tostring(ObjectPlayerSide(held))) end", "lifetime");
	s_lua->call("keep", pushHandle, source);
	s_lua->call("check");
	TheGameLogic->destroyObject(source);
}

void luaProbe(const RetailTestCommands::Context&)
{
	if (s_lua)
		s_lua->call("check");
}
}

namespace RetailTestCommands
{
void registerRetailLifetimeTestCommands()
{
	registerAction("lifetime-particles-save", particlesSave);
	registerAction("lifetime-particles-probe", particlesProbe);
	registerAction("lifetime-ambient-arm", ambientArm);
	registerAction("lifetime-ambient", ambientDestroy);
	registerAction("lifetime-ambient-probe", ambientProbe);
	registerAction("lifetime-lua", luaKeep);
	registerAction("lifetime-lua-probe", luaProbe);
}
}
