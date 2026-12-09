#include "renderspikelog.h"

#include <gtest/gtest.h>

#include <atomic>
#include <cstdlib>
#include <string>
#include <thread>

namespace
{
unsigned LoadsOf(const std::string &line)
{
	const auto at = line.find("loads=");
	return at == std::string::npos ? 0u : static_cast<unsigned>(std::strtoul(line.c_str() + at + 6, nullptr, 10));
}
}

TEST(SpikeLogTest, NotesFromTwoThreadsAreAllCounted)
{
	RenderSpikeLog::setThresholdMs(0.0);
	constexpr unsigned perThread = 10000;
	std::atomic<bool> done{false};
	unsigned counted = 0;
	std::thread first([] { for (unsigned i = 0; i < perThread; ++i) RenderSpikeLog::note("pipe", "a"); });
	std::thread second([] { for (unsigned i = 0; i < perThread; ++i) RenderSpikeLog::note("pipe", "b"); });
	std::thread frames([&] {
		while (!done)
			counted += LoadsOf(RenderSpikeLog::takeFrameLine(1, 0.0, 0.0));
	});
	first.join();
	second.join();
	done = true;
	frames.join();
	counted += LoadsOf(RenderSpikeLog::takeFrameLine(2, 0.0, 0.0));
	EXPECT_EQ(counted, 2 * perThread);
}

TEST(SpikeLogTest, NewKindsPrint)
{
	RenderSpikeLog::setThresholdMs(0.0);
	RenderSpikeLog::note("pipe", "p");
	RenderSpikeLog::note("shader", "s");
	RenderSpikeLog::note("upload", "u");
	RenderSpikeLog::note("buffer", "b");
	const std::string line = RenderSpikeLog::takeFrameLine(3, 1.0, 1.0);
	for (const char *kind : {" pipe:p|", " shader:s|", " upload:u|", " buffer:b|"})
		EXPECT_NE(line.find(kind), std::string::npos) << kind << " in " << line;
}
