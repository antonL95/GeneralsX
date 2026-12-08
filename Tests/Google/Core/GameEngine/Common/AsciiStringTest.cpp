/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <gtest/gtest.h>
#include <thread>
#include <vector>

#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"

TEST(AsciiString, FormatAndConcat)
{
	AsciiString text;
	text.format("%s %d", "Generals", 2003);
	text.concat("!");
	EXPECT_STREQ(text.str(), "Generals 2003!");
	EXPECT_EQ(text.getLength(), 14);
}

TEST(AsciiString, SharedBufferSurvivesMoreThan65535Copies)
{
	AsciiString a("shared");
	{
		std::vector<AsciiString> copies(70000, a);
	}
	EXPECT_STREQ(a.str(), "shared");
	AsciiString b = a;
	b.concat("x");
	EXPECT_STREQ(a.str(), "shared");
	EXPECT_STREQ(b.str(), "sharedx");
}

TEST(AsciiString, ConcurrentCopiesAndWritesKeepSharedBuffer)
{
	AsciiString a("shared");
	auto work = [&a] {
		for (int i = 0; i < 200000; ++i)
		{
			AsciiString c = a;
			c.concat("x");
		}
	};
	std::thread t1(work);
	std::thread t2(work);
	t1.join();
	t2.join();
	EXPECT_STREQ(a.str(), "shared");
}

TEST(UnicodeString, SharedBufferSurvivesMoreThan65535Copies)
{
	UnicodeString a(L"shared");
	{
		std::vector<UnicodeString> copies(70000, a);
	}
	EXPECT_STREQ(a.str(), L"shared");
	UnicodeString b = a;
	b.concat(L"x");
	EXPECT_STREQ(a.str(), L"shared");
	EXPECT_STREQ(b.str(), L"sharedx");
}
