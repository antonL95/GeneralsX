#pragma once

#include <iterator>
namespace HordeTarget
{
enum class Choice { Nearest, Draw };

template <class Members, class Position, class Eligible, class Accept, class Random>
auto select(const Members& members, const Position& origin, Choice choice, Eligible eligible, Accept accept, Random random)
{
	using std::begin;
	typename std::iterator_traits<decltype(begin(members))>::value_type best = nullptr;
	float bestScore = 0.0f;
	for (auto* candidate : members)
	{
		if (!eligible(candidate))
			continue;
		const auto& pos = *candidate->getPosition();
		const float x = origin.x - pos.x;
		const float y = origin.y - pos.y;
		const float factor = choice == Choice::Draw ? 1.0f + random() : 1.0f;
		const float score = (x * x + y * y) * factor * factor;
		if (best && (score > bestScore || (score == bestScore && candidate->getID() >= best->getID())))
			continue;
		if (accept(candidate))
		{
			best = candidate;
			bestScore = score;
		}
	}
	return best;
}
}
