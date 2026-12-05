#include "W3DDevice/GameClient/W3DLayerBuffers.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

void Mark_Written(std::map<std::uint32_t, std::uint32_t> &written, std::uint32_t offset, std::uint32_t bytes)
{
	std::uint32_t begin = offset;
	std::uint32_t end = offset + bytes;
	auto next = written.upper_bound(begin);
	if (next != written.begin())
	{
		auto previous = std::prev(next);
		if (previous->second >= begin)
		{
			begin = previous->first;
			end = std::max(end, previous->second);
			next = written.erase(previous);
		}
	}
	while (next != written.end() && next->first <= end)
	{
		end = std::max(end, next->second);
		next = written.erase(next);
	}
	written.emplace(begin, end);
}

namespace
{
bool Lock_For_Reading(const void *buffer, bool index, std::uint32_t bytes, std::vector<std::uint8_t> &copy)
{
	BYTE *data = nullptr;
	if (index)
	{
		auto *d3d = static_cast<IDirect3DIndexBuffer8 *>(const_cast<void *>(buffer));
		if (FAILED(d3d->Lock(0, 0, &data, D3DLOCK_READONLY)) || data == nullptr)
			return false;
		copy.assign(data, data + bytes);
		d3d->Unlock();
		return true;
	}
	auto *d3d = static_cast<IDirect3DVertexBuffer8 *>(const_cast<void *>(buffer));
	if (FAILED(d3d->Lock(0, 0, &data, D3DLOCK_READONLY)) || data == nullptr)
		return false;
	copy.assign(data, data + bytes);
	d3d->Unlock();
	return true;
}
}

W3DLayerBuffers::W3DLayerBuffers(Render::Device &device) : Layer(device)
{
	DX8Wrapper::Set_Buffer_Observer(this);
}

W3DLayerBuffers::~W3DLayerBuffers()
{
	DX8Wrapper::Set_Buffer_Observer(nullptr);
	for (auto &entry : Twins)
		Layer.Release_Buffer(entry.second.id);
}

void W3DLayerBuffers::Buffer_Created(const void *buffer, bool index, unsigned bytes, bool dynamic)
{
	if (dynamic)
	{
		++Totals.dynamic;
		return;
	}
	Render::BufferDesc desc;
	desc.usage = index ? Render::BufferUsage::Index : Render::BufferUsage::Vertex;
	desc.bytes = bytes;
	desc.label = index ? "w3d-index" : "w3d-vertex";
	const Render::BufferId id = bytes == 0 ? Render::BufferId{} : Layer.Create_Buffer(desc);
	if (!id)
	{
		++Totals.failed;
		return;
	}
	Buffer_Released(buffer);
	W3DLayerBufferTwin twin;
	twin.id = id;
	twin.index = index;
	twin.bytes = bytes;
	twin.createdFrame = Frame;
	Twins.insert_or_assign(buffer, std::move(twin));
	++Totals.created;
	++Totals.live;
	Totals.liveBytes += bytes;
}

void W3DLayerBuffers::Buffer_Written(const void *buffer, unsigned offset, unsigned bytes, const void *data)
{
	const auto found = Twins.find(buffer);
	if (found == Twins.end())
		return;
	W3DLayerBufferTwin &twin = found->second;
	if (offset > twin.bytes || bytes > twin.bytes - offset)
	{
		++Totals.ignoredWrites;
		return;
	}
	Layer.Update_Buffer(twin.id, offset, data, bytes);
	Mark_Written(twin.written, offset, bytes);
	++Totals.writes;
	Totals.writtenBytes += bytes;
}

void W3DLayerBuffers::Buffer_Released(const void *buffer)
{
	const auto found = Twins.find(buffer);
	if (found == Twins.end())
		return;
	Layer.Release_Buffer(found->second.id);
	Totals.liveBytes -= found->second.bytes;
	--Totals.live;
	++Totals.released;
	Twins.erase(found);
}

const W3DLayerBufferTwin *W3DLayerBuffers::Find(const void *buffer) const
{
	const auto found = Twins.find(buffer);
	return found == Twins.end() ? nullptr : &found->second;
}

void W3DLayerBuffers::Print_Counts(unsigned frame) const
{
	std::fprintf(stderr,
		"TEST layer-buffers frame=%u created=%llu released=%llu live=%llu live_bytes=%llu dynamic=%llu failed=%llu writes=%llu "
		"written_bytes=%llu ignored_writes=%llu\n",
		frame, static_cast<unsigned long long>(Totals.created), static_cast<unsigned long long>(Totals.released),
		static_cast<unsigned long long>(Totals.live), static_cast<unsigned long long>(Totals.liveBytes),
		static_cast<unsigned long long>(Totals.dynamic), static_cast<unsigned long long>(Totals.failed),
		static_cast<unsigned long long>(Totals.writes), static_cast<unsigned long long>(Totals.writtenBytes),
		static_cast<unsigned long long>(Totals.ignoredWrites));
}

W3DLayerBufferAudit W3DLayerBuffers::Audit(unsigned frame)
{
	W3DLayerBufferAudit audit;
	audit.frame = frame;
	std::vector<std::pair<std::uint32_t, const void *>> order;
	order.reserve(Twins.size());
	for (const auto &entry : Twins)
		order.emplace_back(entry.second.id.value, entry.first);
	std::sort(order.begin(), order.end());
	std::vector<std::uint8_t> expected;
	std::map<std::tuple<bool, std::uint32_t, unsigned>, std::uint32_t> unwrittenGroups;
	for (const auto &entry : order)
	{
		const W3DLayerBufferTwin &twin = Twins.at(entry.second);
		++audit.buffers;
		if (twin.written.empty())
		{
			++audit.unwritten;
			++unwrittenGroups[std::make_tuple(twin.index, twin.bytes, twin.createdFrame)];
			continue;
		}
		if (!Lock_For_Reading(entry.second, twin.index, twin.bytes, expected))
		{
			++audit.lockFailed;
			continue;
		}
		bool matched = true;
		for (const auto &range : twin.written)
		{
			const std::uint32_t bytes = range.second - range.first;
			const Render::ReadbackId readback = Layer.Read_Buffer(twin.id, range.first, bytes);
			const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
			while (readback && !Layer.Readback_Ready(readback) && std::chrono::steady_clock::now() < end)
				std::this_thread::sleep_for(std::chrono::microseconds(200));
			std::vector<std::uint8_t> actual(bytes);
			if (!readback || !Layer.Take_Readback(readback, actual.data(), bytes))
			{
				++audit.readbackFailed;
				matched = false;
				continue;
			}
			++audit.ranges;
			audit.bytes += bytes;
			if (std::memcmp(actual.data(), expected.data() + range.first, bytes) == 0)
				continue;
			matched = false;
			if (audit.printed < 20)
			{
				++audit.printed;
				std::uint32_t first = 0;
				while (first < bytes && actual[first] == expected[range.first + first])
					++first;
				std::fprintf(stderr,
					"TEST buffer-audit-mismatch frame=%u kind=%s bytes=%u range=%u+%u first_offset=%u expected=%u actual=%u "
					"created_frame=%u\n",
					frame, twin.index ? "index" : "vertex", twin.bytes, range.first, bytes, range.first + first,
					expected[range.first + first], actual[first], twin.createdFrame);
			}
		}
		++audit.checked;
		if (matched)
			++audit.matched;
		else
			++audit.mismatched;
	}
	for (const auto &group : unwrittenGroups)
		std::fprintf(stderr, "TEST buffer-audit-unwritten frame=%u kind=%s bytes=%u created_frame=%u count=%u\n", frame,
			std::get<0>(group.first) ? "index" : "vertex", std::get<1>(group.first), std::get<2>(group.first), group.second);
	std::fprintf(stderr,
		"TEST buffer-audit frame=%u buffers=%llu checked=%llu matched=%llu mismatched=%llu unwritten=%llu ranges=%llu bytes=%llu "
		"lock_failed=%llu readback_failed=%llu\n",
		frame, static_cast<unsigned long long>(audit.buffers), static_cast<unsigned long long>(audit.checked),
		static_cast<unsigned long long>(audit.matched), static_cast<unsigned long long>(audit.mismatched),
		static_cast<unsigned long long>(audit.unwritten), static_cast<unsigned long long>(audit.ranges),
		static_cast<unsigned long long>(audit.bytes), static_cast<unsigned long long>(audit.lockFailed),
		static_cast<unsigned long long>(audit.readbackFailed));
	return audit;
}
