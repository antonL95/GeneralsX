#include <gtest/gtest.h>

#include "Common/AsciiString.h"

#include "Common/Snapshot.h"
#include "Common/XferCRC.h"
#include "Common/XferDeepCRC.h"
#include "Common/UnicodeString.h"
#include "Common/XferRecord.h"

#include <cstdint>
#include <vector>

namespace
{
std::uint32_t next(std::uint32_t &state)
{
	state ^= state << 13;
	state ^= state >> 17;
	state ^= state << 5;
	return state;
}

class Calls : public Snapshot
{
public:
	Calls(std::uint32_t seed, int depth) : m_seed(seed), m_depth(depth) {}

	void crc(Xfer *xfer) override
	{
		std::uint32_t state = m_seed;
		const int calls = static_cast<int>(next(state) % 12);
		for (int call = 0; call < calls; ++call)
		{
			std::vector<unsigned char> bytes(next(state) % 19);
			for (unsigned char &byte : bytes)
				byte = static_cast<unsigned char>(next(state));
			xfer->xferUser(bytes.data(), static_cast<Int>(bytes.size()));
			xfer->beginBlock();
			if (m_depth > 0 && next(state) % 3 == 0)
			{
				Calls nested(next(state) | 1u, m_depth - 1);
				xfer->xferSnapshot(&nested);
			}
			xfer->endBlock();
			xfer->skip(4);
		}
	}

protected:
	void xfer(Xfer *) override {}
	void loadPostProcess() override {}

private:
	std::uint32_t m_seed;
	int m_depth;
};

class Strings : public Snapshot
{
public:
	void crc(Xfer *xfer) override
	{
		AsciiString name("MordorFellBeast");
		AsciiString empty;
		UnicodeString title;
		title.translate(name);
		xfer->xferAsciiString(&name);
		xfer->xferAsciiString(&empty);
		xfer->xferUnicodeString(&title);
		xfer->xferMarkerLabel("MARKER:Strings");
		xfer->xferLogString("log line");
		Int value = 7;
		xfer->xferInt(&value);
	}

protected:
	void xfer(Xfer *) override {}
	void loadPostProcess() override {}
};

class DeepTarget : public XferDeepCRC
{
public:
	DeepTarget() : m_bytes(4096) { m_buffer = &m_bytes; m_bufferIndex = 0; }
	std::vector<UnsignedByte> written() const { return {m_bytes.begin(), m_bytes.begin() + m_bufferIndex}; }

private:
	std::vector<UnsignedByte> m_bytes;
};

UnsignedInt directCrc(const std::vector<std::uint32_t> &seeds)
{
	XferCRC crc;
	for (std::uint32_t seed : seeds)
	{
		Calls calls(seed, 2);
		crc.xferSnapshot(&calls);
	}
	return crc.getCRC();
}
}

TEST(XferRecordTest, ReplayEqualsDirectForRandomCallSequences)
{
	std::vector<std::uint32_t> seeds;
	std::uint32_t state = 0x12345678u;
	for (int i = 0; i < 300; ++i)
		seeds.push_back(next(state));

	std::vector<unsigned char> storage;
	storage.reserve(1u << 20);
	XferRecord record(storage);
	for (std::uint32_t seed : seeds)
	{
		Calls calls(seed, 2);
		record.xferSnapshot(&calls);
	}
	ASSERT_TRUE(record.complete());

	XferCRC replayed;
	replayed.replay(storage.data(), storage.data() + storage.size());
	EXPECT_EQ(replayed.getCRC(), directCrc(seeds));
}

TEST(XferRecordTest, TailBytesPerCallKept)
{
	unsigned char bytes[7] = {1, 2, 3, 4, 5, 6, 7};
	XferCRC direct;
	std::vector<unsigned char> storage;
	storage.reserve(256);
	XferRecord record(storage);
	for (Int size = 0; size <= 7; ++size)
	{
		direct.xferUser(bytes, size);
		record.xferUser(bytes, size);
	}
	XferCRC replayed;
	replayed.replay(storage.data(), storage.data() + storage.size());
	EXPECT_EQ(replayed.getCRC(), direct.getCRC());
}

TEST(XferRecordTest, FullStorageIsReportedAndNeverGrown)
{
	std::vector<unsigned char> storage;
	storage.reserve(16);
	const std::size_t capacity = storage.capacity();
	XferRecord record(storage);
	unsigned char bytes[64] = {};
	record.xferUser(bytes, 64);
	EXPECT_FALSE(record.complete());
	EXPECT_EQ(storage.capacity(), capacity);
}

TEST(XferRecordTest, ReplayEqualsTheDeepXferByteForByte)
{
	Strings strings;
	DeepTarget direct;
	direct.xferSnapshot(&strings);

	std::vector<unsigned char> storage;
	storage.reserve(4096);
	XferRecord record(storage);
	record.xferSnapshot(&strings);
	ASSERT_TRUE(record.complete());
	DeepTarget replayed;
	replayed.replay(storage.data(), storage.data() + storage.size());

	EXPECT_EQ(replayed.getCRC(), direct.getCRC());
	EXPECT_EQ(replayed.written(), direct.written());
}
