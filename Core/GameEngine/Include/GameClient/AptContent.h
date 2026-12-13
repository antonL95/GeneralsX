#pragma once

#include "GameClient/AptPlayer.h"

#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "Precompiled/BaseTypes.h"

using AptContent = std::function<void(const AptResolved &placement, Real x, Real y, Real scale)>;

class AptContentMap
{
public:
	void set(std::string instancePath, AptContent draw) { m_content[std::move(instancePath)] = std::move(draw); }

	bool has(const std::string &instancePath) const { return m_content.count(instancePath) != 0; }

	void dispatch(const std::vector<AptResolved> &placements, Real x, Real y, Real scale,
		const std::function<void(const AptResolved &)> &art) const
	{
		for (const AptResolved &placement : placements)
		{
			const auto found = m_content.find(placement.instancePath);
			if (found != m_content.end())
				found->second(placement, x, y, scale);
			else if (art)
				art(placement);
		}
	}

private:
	std::map<std::string, AptContent> m_content;
};
