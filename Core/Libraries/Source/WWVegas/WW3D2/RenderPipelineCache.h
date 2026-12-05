#pragma once

#include "RenderDevice.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace Render
{

using PipelineKey = std::array<std::uint32_t, 64>;

PipelineKey Pipeline_Key(const PipelineDesc &desc);

struct PipelineCacheStats
{
	std::size_t created = 0;
	std::size_t hits = 0;
	std::size_t failures = 0;
	std::size_t refused = 0;
	std::size_t warmed = 0;
};

class PipelineCache
{
public:
	using CreateFunction = std::function<PipelineId(const PipelineDesc &, std::string *)>;

	explicit PipelineCache(CreateFunction create);

	PipelineId Get(const PipelineDesc &desc, std::string *error);
	std::size_t Warm(const std::vector<PipelineDesc> &descs, std::vector<std::string> *errors);
	bool Contains(const PipelineDesc &desc) const;
	std::size_t Size() const { return Pipelines.size(); }
	const PipelineCacheStats &Stats() const { return Counts; }

private:
	CreateFunction Create;
	std::map<PipelineKey, PipelineId> Pipelines;
	std::map<PipelineKey, std::string> Failed;
	PipelineCacheStats Counts;
};

}
