#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if RTS_ZEROHOUR
#include <cstdio>

#include "GameClient/ParticleSys.h"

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
}
#endif

namespace RetailTestCommands
{
void registerRetailLifetimeTestCommands()
{
#if RTS_ZEROHOUR
	registerAction("lifetime-particles-save", particlesSave);
	registerAction("lifetime-particles-probe", particlesProbe);
#endif
}
}
