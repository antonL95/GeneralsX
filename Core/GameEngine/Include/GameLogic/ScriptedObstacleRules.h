#pragma once

namespace ScriptedObstacleRules
{
struct Structure
{
	bool structure = false;
	bool blastCrater = false;
	bool wall = false;
	bool gate = false;
	bool castlePiece = false;
	bool geometryUpgrade = false;
};

inline bool staysOpenGround(const Structure& created)
{
	return created.structure && !created.blastCrater && !created.wall && !created.gate && !created.castlePiece && !created.geometryUpgrade;
}
}
