#pragma once

#include "GameLogic/RestOrder.h"

#include <vector>

template<class Id, class Field>
void visitHordeDecisions(bool& placesChanged, std::vector<Id>& walkers, bool& marchHasStepped, RestOrder& rest, Field&& field)
{
	auto walkerCount = static_cast<unsigned int>(walkers.size());
	field(placesChanged);
	field(walkerCount);
	for (Id& walker : walkers)
		field(walker);
	field(marchHasStepped);
	field(rest.request);
	field(rest.orderFrame);
	field(rest.requestFrame);
	field(rest.requested.x);
	field(rest.requested.y);
}
