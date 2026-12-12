#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

struct ProjectionKey
{
	std::array<std::uint32_t, 28> values{};
	const void *geometry = nullptr;
	const void *uv = nullptr;
	std::uint64_t pose = 0;

	bool operator==(const ProjectionKey &) const = default;
};

struct ProjectionCache
{
	ProjectionKey key;
	std::vector<std::byte> stored;
	bool seen = false;

	template<class Project>
	bool fill(const ProjectionKey &next, std::span<std::byte> out, Project project)
	{
		const bool repeated = seen && key == next;
		if (repeated && stored.size() == out.size() && !out.empty())
		{
			std::memcpy(out.data(), stored.data(), out.size());
			return true;
		}
		project();
		if (repeated)
			stored.assign(out.begin(), out.end());
		else
			stored.clear();
		key = next;
		seen = true;
		return false;
	}
};
