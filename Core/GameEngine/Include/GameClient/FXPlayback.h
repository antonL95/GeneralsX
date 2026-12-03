#pragma once

#include <cstdint>
#include <vector>

#include "Common/GameType.h"
#include "Lib/BaseType.h"
#include "WWMath/matrix3d.h"

class AsciiString;
class FXList;
class FXNugget;
class Object;

struct FXSubject
{
	FXSubject() = default;
	explicit FXSubject(const Object* object);

	Bool present = FALSE;
	ObjectID objectID = INVALID_ID;
	DrawableID drawableID = INVALID_DRAWABLE_ID;
	Int playerIndex = -1;
	Real boundingRadius = 0.0f;
	Coord3D position{};
	Matrix3D transform{true};
};

struct FXBuffTarget
{
	const FXNugget* nugget = nullptr;
	ObjectID objectID = INVALID_ID;
	const AsciiString* art = nullptr;
};

struct FXPlayback
{
	enum class Viewer
	{
		Other,
		Owner,
		Ally
	};

	const Coord3D* getSecondary() const { return hasSecondary ? &secondary : nullptr; }
	const Matrix3D* getTransform() const { return hasTransform ? &transform : nullptr; }

	const FXList* list = nullptr;
	std::uint64_t accepted = 0;
	Bool onObject = FALSE;
	Bool hasTransform = FALSE;
	Bool hasSecondary = FALSE;
	Viewer viewer = Viewer::Other;
	Int viewerIndex = -1;
	Real speed = 0.0f;
	Real overrideRadius = 0.0f;
	Coord3D primary{};
	Coord3D secondary{};
	Matrix3D transform{true};
	FXSubject source;
	FXSubject target;
	std::vector<FXBuffTarget> buffs;
};
