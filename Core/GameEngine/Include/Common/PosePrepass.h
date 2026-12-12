#pragma once

#include "Common/JobPool.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <vector>

template<class Member>
std::size_t preparePoses(JobPool &jobs, std::vector<Member *> &members, bool needNormals)
{
	std::sort(members.begin(), members.end());
	members.erase(std::unique(members.begin(), members.end()), members.end());

	struct Work
	{
		Member *const *members;
		bool needNormals;
		std::atomic<std::size_t> changed{0};
	} work{members.data(), needNormals};

	jobs.parallelFor(members.size(), 4, [&work](std::size_t begin, std::size_t end) {
		std::size_t changed = 0;
		for (std::size_t i = begin; i < end; ++i)
			changed += work.members[i]->Prepare_Pose(work.needNormals) ? 1 : 0;
		work.changed.fetch_add(changed, std::memory_order_relaxed);
	});
	return work.changed.load(std::memory_order_relaxed);
}
