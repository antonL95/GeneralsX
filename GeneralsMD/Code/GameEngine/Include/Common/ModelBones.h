#pragma once

#include "Common/GameCommon.h"
#include "Common/GameType.h"
#include "Common/GameType.h"
#include "Common/ModelState.h"

class Matrix3D;
class ThingTemplate;
struct Coord3D;

struct ModelBoneSource
{
	const ThingTemplate* thingTemplate;
	Real scale;
	const ModelConditionFlags& conditions;
	const Matrix3D* missingBoneTransform;

	Int getPristineBonePositions(const char* boneNamePrefix, Int startIndex, Coord3D* positions, Matrix3D* transforms, Int maxBones) const;
	Bool getProjectileLaunchOffset(WeaponSlotType wslot, Int specificBarrelToUse, Matrix3D* launchPos, WhichTurretType tur, Coord3D* turretRotPos, Coord3D* turretPitchPos) const;
	Int getBarrelCount(WeaponSlotType wslot) const;
};

class ModelBoneData
{
public:
	virtual Int getPristineBonePositions(const ModelBoneSource& source, const char* boneNamePrefix, Int startIndex, Coord3D* positions, Matrix3D* transforms, Int maxBones) const = 0;
	virtual Bool getProjectileLaunchOffset(const ModelBoneSource& source, WeaponSlotType wslot, Int specificBarrelToUse, Matrix3D* launchPos, WhichTurretType tur, Coord3D* turretRotPos, Coord3D* turretPitchPos) const = 0;
	virtual Int getBarrelCount(const ModelBoneSource& source, WeaponSlotType wslot) const = 0;

protected:
	~ModelBoneData() = default;
};
