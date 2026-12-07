#include <gtest/gtest.h>

#include "WWLib/refcount.h"

#include <thread>

namespace
{

struct Counted : RefCountClass
{
	static inline int deleted = 0;

	void Delete_This() override
	{
		++deleted;
		delete this;
	}
};

}

TEST(RefCountThreadTest, TwoThreadsKeepTheCount)
{
	Counted::deleted = 0;
	auto* c = new Counted;
	auto work = [c]
	{
		for (int i = 0; i < 1000000; ++i)
		{
			c->Add_Ref();
			c->Release_Ref();
		}
	};
	std::thread a(work);
	std::thread b(work);
	a.join();
	b.join();
	EXPECT_EQ(c->Num_Refs(), 1);
	c->Release_Ref();
	EXPECT_EQ(Counted::deleted, 1);
}

TEST(RefCountThreadTest, ReleaseToZeroOnDeferThreadQueuesDelete)
{
	Counted::deleted = 0;
	auto* c = new Counted;
	std::thread t([c]
	{
		RefCountClass::Set_Deferred_Delete_Thread(std::this_thread::get_id());
		c->Release_Ref();
		RefCountClass::Clear_Deferred_Delete_Thread();
	});
	t.join();
	EXPECT_EQ(Counted::deleted, 0);
	EXPECT_EQ(RefCountClass::Drain_Deferred_Deletes(), 1u);
	EXPECT_EQ(Counted::deleted, 1);
	EXPECT_EQ(RefCountClass::Drain_Deferred_Deletes(), 0u);
}

TEST(RefCountThreadTest, ReleaseToZeroElsewhereDeletesAtOnce)
{
	Counted::deleted = 0;
	RefCountClass::Clear_Deferred_Delete_Thread();
	auto* c = new Counted;
	c->Release_Ref();
	EXPECT_EQ(Counted::deleted, 1);
	EXPECT_EQ(RefCountClass::Drain_Deferred_Deletes(), 0u);
}
