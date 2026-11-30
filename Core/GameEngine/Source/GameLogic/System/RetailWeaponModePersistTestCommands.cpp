#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "Common/ModelState.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"

namespace
{
Bool hasNamedUpgrade(const Object* object, const char* name)
{
	const UpgradeTemplate* upgrade = TheUpgradeCenter->findUpgrade(name);
	return upgrade && object->hasUpgrade(upgrade);
}

void refreshReload(const RetailTestCommands::Context& ctx)
{
	Object* object = ctx.requireObject();
	const SpecialPowerTemplate* power = TheSpecialPowerStore->findSpecialPowerTemplate(ctx.argument);
	if (SpecialPowerModuleInterface* module = object && power ? object->getSpecialPowerModule(power) : nullptr)
		module->setReadyFrame(ctx.frame);
}

void probeWeaponModePersist(const RetailTestCommands::Context& ctx)
{
	const Object* object = ctx.requireObject();
	if (!object)
		return;
	const Drawable* drawable = object->getDrawable();
	std::fprintf(stderr, "TEST weapon-mode-persist frame=%u set=%s toggled=%d level2=%d level3=%d\n",
		ctx.frame, object->getCommandSetString().str(),
		drawable && drawable->getModelConditionFlags().test(MODELCONDITION_WEAPONSET_TOGGLE_1) ? 1 : 0,
		hasNamedUpgrade(object, "Upgrade_MiniHordeLvl2") ? 1 : 0,
		hasNamedUpgrade(object, "Upgrade_MiniHordeLvl3") ? 1 : 0);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailWeaponModePersistTestCommands()
{
#if !RTS_GENERALS
	registerAction("weapon-mode-persist-probe", probeWeaponModePersist);
	registerAction("weapon-mode-persist-reload", refreshReload);
#endif
}
}
