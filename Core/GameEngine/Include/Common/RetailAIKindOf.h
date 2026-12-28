#pragma once

#include <string_view>

namespace RetailAIKindOf
{
inline constexpr const char* names[] = {
	"INFANTRY", "ARCHER", "PIKEMAN", "CAVALRY", "CREEP", "CREEP_STRUCTURE", "STRUCTURE", "SIEGEWEAPON",
	"SLAYER", "WALL", "HERO", "BATTLE_TOWER", "SHIP_BATTLESHIP", "SHIP_BOMBARD", "MONSTER", "FLYERS",
	"PATROL", "SPAM", nullptr
};
inline constexpr int INFANTRY = 0;
static_assert(std::string_view(names[INFANTRY]) == "INFANTRY");
inline constexpr int STRUCTURE = 6;
static_assert(std::string_view(names[STRUCTURE]) == "STRUCTURE");
inline constexpr int ARCHER = 1;
static_assert(std::string_view(names[ARCHER]) == "ARCHER");
inline constexpr int HERO = 10;
static_assert(std::string_view(names[HERO]) == "HERO");
inline constexpr int FLYERS = 15;
static_assert(std::string_view(names[FLYERS]) == "FLYERS");
inline constexpr int PATROL = 16;
static_assert(std::string_view(names[PATROL]) == "PATROL");
}
