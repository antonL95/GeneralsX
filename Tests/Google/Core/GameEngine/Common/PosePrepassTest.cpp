#include <gtest/gtest.h>

#include "Common/JobPool.h"
#include "Common/PosePrepass.h"

#include <atomic>
#include <vector>

namespace
{
struct Member
{
	std::atomic<int> calls{0};
	std::atomic<bool> normals{false};
	bool stale = true;

	bool Prepare_Pose(bool needNormals)
	{
		++calls;
		normals = needNormals;
		return stale;
	}
};
}

TEST(PosePrepassTest, PreparesEveryMemberExactlyOnce)
{
	JobPool jobs(4);
	std::vector<Member> members(100);
	std::vector<Member *> list;
	for (Member &member : members)
	{
		list.push_back(&member);
		list.push_back(&member);
	}
	EXPECT_EQ(preparePoses(jobs, list, true), 100u);
	for (const Member &member : members)
	{
		EXPECT_EQ(member.calls, 1);
		EXPECT_TRUE(member.normals);
	}
}

TEST(PosePrepassTest, CountsOnlyTheMembersWhosePoseChanged)
{
	JobPool jobs(4);
	std::vector<Member> members(10);
	std::vector<Member *> list;
	for (std::size_t i = 0; i < members.size(); ++i)
	{
		members[i].stale = i % 2 == 0;
		list.push_back(&members[i]);
	}
	EXPECT_EQ(preparePoses(jobs, list, false), 5u);
}
