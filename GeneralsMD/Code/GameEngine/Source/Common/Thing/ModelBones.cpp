#include "PreRTS.h"

#include "Common/GameLOD.h"
#include "Common/GlobalData.h"
#include "Common/ModelBones.h"
#include "Common/Module.h"
#include "Common/ThingTemplate.h"

static const ModelBoneData* findBoneData(const ModuleInfo& modules, Int index)
{
	const ModuleData* data = modules.getNthData(index);
	if (!data || (TheGlobalData->m_useDrawModuleLOD && data->getMinimumRequiredGameLOD() > TheGameLODManager->getDrawModuleLODLevel()))
		return nullptr;
	return data->getModelBoneData();
}

Int ModelBoneSource::getPristineBonePositions(const char* boneNamePrefix, Int startIndex, Coord3D* positions, Matrix3D* transforms, Int maxBones) const
{
	const ModuleInfo& modules = thingTemplate->getDrawModuleInfo();
	Int count = 0;
	for (Int i = 0; i < modules.getCount() && count < maxBones; ++i)
	{
		const ModelBoneData* bones = findBoneData(modules, i);
		if (!bones)
			continue;
		count += bones->getPristineBonePositions(*this, boneNamePrefix, startIndex,
			positions ? positions + count : nullptr, transforms ? transforms + count : nullptr, maxBones - count);
	}
	return count;
}

Bool ModelBoneSource::getProjectileLaunchOffset(WeaponSlotType wslot, Int specificBarrelToUse, Matrix3D* launchPos, WhichTurretType tur, Coord3D* turretRotPos, Coord3D* turretPitchPos) const
{
	const ModuleInfo& modules = thingTemplate->getDrawModuleInfo();
	for (Int i = 0; i < modules.getCount(); ++i)
	{
		const ModelBoneData* bones = findBoneData(modules, i);
		if (bones && bones->getProjectileLaunchOffset(*this, wslot, specificBarrelToUse, launchPos, tur, turretRotPos, turretPitchPos))
			return TRUE;
	}
	return FALSE;
}

Int ModelBoneSource::getBarrelCount(WeaponSlotType wslot) const
{
	const ModuleInfo& modules = thingTemplate->getDrawModuleInfo();
	for (Int i = 0; i < modules.getCount(); ++i)
	{
		const ModelBoneData* bones = findBoneData(modules, i);
		if (!bones)
			continue;
		const Int count = bones->getBarrelCount(*this, wslot);
		if (count != 0)
			return count;
	}
	return 0;
}
