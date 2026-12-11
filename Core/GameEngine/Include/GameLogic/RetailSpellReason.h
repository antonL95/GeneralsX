#pragma once

#include <string>
#include <string_view>

#include "Lib/BaseType.h"

class CommandButton;
class Object;
class Player;
class SpecialPowerModuleInterface;
class SpecialPowerTemplate;

namespace RetailTestCommands
{
enum class SpellAim
{
	Self,
	AtObject,
	AtLocation,
	MissingOwnObject,
	Unknown
};

struct SpellCast
{
	Object* book = nullptr;
	const SpecialPowerTemplate* power = nullptr;
	SpecialPowerModuleInterface* module = nullptr;
	const CommandButton* button = nullptr;
	UnsignedInt options = 0;
	SpellAim aim = SpellAim::Unknown;
	Object* target = nullptr;
	Coord3D point = {0.0f, 0.0f, 0.0f};
};

Object* findLivingByTemplate(const Player* player, const char* templateName);
bool parseWorldPoint(const char* text, Coord3D& out);
SpellCast resolveSpellCast(const Player& player, const char* powerName, std::string_view argument);
bool checkSpellCast(const SpellCast& cast, const char** refusal);
void fireSpellCast(const SpellCast& cast);
std::string describeSpellCheck(const SpellCast& cast, UnsignedInt frame, bool allowed, const char* refusal);
}
