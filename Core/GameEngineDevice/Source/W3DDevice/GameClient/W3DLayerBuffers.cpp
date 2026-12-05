#include "W3DDevice/GameClient/W3DLayerBuffers.h"

#include "W3DDevice/GameClient/W3DTextureAudit.h"
#include "W3DDevice/GameClient/W3DWater.h"
#include "WW3D2/mesh.h"

#include <cxxabi.h>
#include <dlfcn.h>
#include <execinfo.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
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

bool Overlaps_Written(const std::map<std::uint32_t, std::uint32_t> &written, std::uint32_t offset, std::uint32_t bytes)
{
	const std::uint32_t end = offset + bytes;
	auto next = written.upper_bound(offset);
	if (next != written.begin() && std::prev(next)->second > offset)
		return true;
	return next != written.end() && next->first < end;
}

namespace
{
std::uint64_t Content_Hash(const void *data, std::size_t bytes)
{
	const auto *bytesIn = static_cast<const std::uint8_t *>(data);
	std::uint64_t hash = 0x9e3779b97f4a7c15ull ^ bytes;
	std::size_t offset = 0;
	for (; offset + 8 <= bytes; offset += 8)
	{
		std::uint64_t word;
		std::memcpy(&word, bytesIn + offset, 8);
		hash = (hash ^ word) * 0xff51afd7ed558ccdull;
		hash ^= hash >> 32;
	}
	for (; offset < bytes; ++offset)
		hash = (hash ^ bytesIn[offset]) * 0x100000001b3ull;
	return hash;
}

std::string Creator()
{
	void *frames[12];
	const int count = backtrace(frames, 12);
	for (int frame = 1; frame < count; ++frame)
	{
		Dl_info info;
		if (dladdr(frames[frame], &info) == 0 || info.dli_sname == nullptr)
			continue;
		int status = 0;
		char *demangled = abi::__cxa_demangle(info.dli_sname, nullptr, nullptr, &status);
		std::string name = status == 0 && demangled != nullptr ? demangled : info.dli_sname;
		std::free(demangled);
		if (name.find("W3DLayerBuffers") != std::string::npos || name.find("DX8Wrapper") != std::string::npos ||
			name.find("VertexBufferClass") != std::string::npos || name.find("IndexBufferClass") != std::string::npos)
			continue;
		const std::size_t open = name.find('(');
		if (open != std::string::npos)
			name.resize(open);
		return name;
	}
	return "-";
}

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

W3DLayerBuffers::W3DLayerBuffers(Render::Device &device, W3DLayerTextures &textures)
	: Layer(device), Textures(textures), Rigid(device), Held(device)
{
	TagCreators = std::getenv("GENERALSX_TEXTURE_AUDIT") != nullptr;
	MirrorAll = std::getenv("GENERALSX_TEST_TWINS_MIRROR_ALL") != nullptr;
	SkipMeshPrewarm = std::getenv("GENERALSX_TEST_MESH_PREWARM_SKIP") != nullptr;
	AuditMeshPrewarm = SkipMeshPrewarm || std::getenv("GENERALSX_TEST_MESH_PREWARM") != nullptr;
	CountWriters = std::getenv("GENERALSX_TEST_RENDER_TIME") != nullptr;
	HashWriters = CountWriters && std::getenv("GENERALSX_TEST_WRITER_HASH") != nullptr;
	if (const char *every = std::getenv("GENERALSX_TEST_HELD_TRIM_EVERY"); every && CountWriters)
		ForcedTrimEvery = static_cast<unsigned>(std::strtoul(every, nullptr, 10));
	DX8Wrapper::Set_Buffer_Observer(this);
	TheDX8MeshRenderer.Set_Mesh_Observer(this);
	RetailFX::Set_Rigid_Mesh_Observer(this);
	RetailFX::Set_Held_Array_Observer(this);
}

W3DLayerBuffers::~W3DLayerBuffers()
{
	RetailFX::Set_Held_Array_Observer(nullptr);
	RetailFX::Set_Rigid_Mesh_Observer(nullptr);
	TheDX8MeshRenderer.Set_Mesh_Observer(nullptr);
	DX8Wrapper::Set_Buffer_Observer(nullptr);
	Mesh_Registrations_Invalidated();
	for (auto &entry : Twins)
		if (entry.second.id)
			Layer.Release_Buffer(entry.second.id);
}

void W3DLayerBuffers::Buffer_Created(const void *buffer, bool index, unsigned bytes, bool dynamic)
{
	Buffer_Released(buffer);
	if (dynamic)
	{
		++Totals.dynamic;
		return;
	}
	++Totals.observed;
	W3DLayerBufferTwin twin;
	twin.index = index;
	twin.bytes = bytes;
	twin.createdFrame = Frame;
	if (TagCreators)
		twin.creator = Creator();
	Twins.insert_or_assign(buffer, std::move(twin));
	++Totals.waiting;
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
	if (!twin.id && MirrorAll && !Create_Twin(twin))
		return;
	if (InFrame)
	{
		const std::string creator = twin.creator.empty() ? std::string("-") : twin.creator;
		++Totals.writtenInFrame;
		++InFrameCreators[creator];
		if (CountWriters)
			++FrameInFrameCreators[creator];
		if (twin.drawnFrame == FrameSerial)
		{
			++Totals.rewrittenAfterDrawn;
			if (Overlaps_Written(twin.written, offset, bytes))
			{
				++Totals.rewrittenOverlapping;
				++OverlappingCreators[creator];
				std::fprintf(stderr, "TEST layer-buffers-overlap frame=%u creator=%s kind=%s bytes=%u range=%u+%u\n", Frame,
					creator.c_str(), twin.index ? "index" : "vertex", twin.bytes, offset, bytes);
			}
			else
			{
				++Totals.rewrittenAppending;
				++AppendingCreators[creator];
			}
		}
	}
	if (twin.id)
		Layer.Update_Buffer(twin.id, offset, data, bytes);
	Mark_Written(twin.written, offset, bytes);
	++Totals.writes;
	Totals.writtenBytes += bytes;
}

bool W3DLayerBuffers::Create_Twin(W3DLayerBufferTwin &twin)
{
	Render::BufferDesc desc;
	desc.usage = twin.index ? Render::BufferUsage::Index : Render::BufferUsage::Vertex;
	desc.bytes = twin.bytes;
	desc.label = twin.index ? "w3d-index" : "w3d-vertex";
	twin.id = Layer.Create_Buffer(desc);
	if (!twin.id)
	{
		++Totals.failed;
		return false;
	}
	--Totals.waiting;
	++Totals.created;
	++Totals.live;
	Totals.liveBytes += twin.bytes;
	return true;
}

Render::BufferId W3DLayerBuffers::Bind(const void *buffer)
{
	const auto found = Twins.find(buffer);
	if (found == Twins.end())
		return {};
	W3DLayerBufferTwin &twin = found->second;
	if (twin.id)
		return twin.id;
	std::vector<std::uint8_t> content;
	if (!Lock_For_Reading(buffer, twin.index, twin.bytes, content))
	{
		++Totals.failed;
		return {};
	}
	if (!Create_Twin(twin))
		return {};
	Layer.Update_Buffer(twin.id, 0, content.data(), twin.bytes);
	twin.written.clear();
	Mark_Written(twin.written, 0, twin.bytes);
	return twin.id;
}

void W3DLayerBuffers::Bind_All()
{
	std::vector<const void *> pending;
	for (const auto &entry : Twins)
		if (!entry.second.id)
			pending.push_back(entry.first);
	for (const void *buffer : pending)
		Bind(buffer);
}

void W3DLayerBuffers::Buffer_Released(const void *buffer)
{
	const auto found = Twins.find(buffer);
	if (found == Twins.end())
		return;
	if (found->second.id)
	{
		Layer.Release_Buffer(found->second.id);
		Totals.liveBytes -= found->second.bytes;
		--Totals.live;
		++Totals.released;
	}
	else
		--Totals.waiting;
	Twins.erase(found);
}

const std::string &W3DLayerBuffers::Caller_Name(const void *caller)
{
	const auto found = CallerNames.find(caller);
	if (found != CallerNames.end())
		return found->second;
	std::string name;
	Dl_info info;
	if (caller != nullptr && dladdr(caller, &info) != 0 && info.dli_sname != nullptr)
	{
		int status = 0;
		char *demangled = abi::__cxa_demangle(info.dli_sname, nullptr, nullptr, &status);
		name = status == 0 && demangled != nullptr ? demangled : info.dli_sname;
		std::free(demangled);
		const std::size_t open = name.find('(');
		if (open != std::string::npos)
			name.resize(open);
	}
	else
	{
		char address[32];
		std::snprintf(address, sizeof(address), "%p", caller);
		name = address;
	}
	return CallerNames.emplace(caller, std::move(name)).first->second;
}

void W3DLayerBuffers::Hash_Span(const std::string &writer, W3DLayerTransientWriter &entry, const void *data, std::size_t bytes)
{
	if (data == nullptr || bytes == 0)
		return;
	std::vector<std::uint64_t> &hashes = FrameSpanHashes[writer];
	const std::uint64_t hash = Content_Hash(data, bytes);
	const auto previous = PreviousSpanHashes.find(writer);
	const std::size_t position = hashes.size();
	if (previous != PreviousSpanHashes.end() && position < previous->second.size() && previous->second[position] == hash)
	{
		++entry.sameSpans;
		entry.sameBytes += bytes;
	}
	if (writer == "effect-terrain")
		std::fprintf(stderr, "TEST layer-writer-span frame=%u writer=%s span=%zu bytes=%zu same=%d\n", Frame, writer.c_str(), position,
			bytes, previous != PreviousSpanHashes.end() && position < previous->second.size() && previous->second[position] == hash);
	hashes.push_back(hash);
	++entry.spans;
}

void W3DLayerBuffers::Set_In_Frame(bool inFrame)
{
	InFrame = inFrame;
	if (!inFrame)
	{
		if (MapMeshBindings && (FirstMapFrame || MeshPrewarmCounts.models || MeshPrewarmCounts.attached))
			Print_Mesh_Prewarm(FirstMapFrame ? "first-frame" : "frame", Frame);
		FirstMapFrame = false;
		MeshPrewarmCounts = {};
		return;
	}
	++FrameSerial;
	DynamicVertexWrites.clear();
	DynamicIndexWrites.clear();
	Drain_Rigid_Releases();
	Rigid.Next_Frame();
	Held.Next_Frame();
	Trim_Held();
}

void W3DLayerBuffers::Trim_Held()
{
	constexpr std::uint64_t UnusedFrames = 300;
	const bool forced = ForcedTrimEvery != 0 && FrameSerial % ForcedTrimEvery == 0;
	const std::uint64_t window = forced ? 0 : UnusedFrames;
	const auto report = [&](const char *set, Render::HeldArrays &arrays) {
		const Render::HeldTrim trim = arrays.Trim(window);
		if (trim.arrays == 0)
			return;
		const Render::HeldArrayStats &stats = arrays.Stats();
		std::fprintf(stderr,
			"TEST layer-held-trim frame=%u set=%s forced=%d trimmed=%llu bytes=%llu arrays=%llu held_bytes=%llu\n", Frame, set,
			forced ? 1 : 0, static_cast<unsigned long long>(trim.arrays), static_cast<unsigned long long>(trim.bytes),
			static_cast<unsigned long long>(stats.arrays), static_cast<unsigned long long>(stats.heldBytes));
	};
	report("rigid", Rigid);
	report("held", Held);
}

void W3DLayerBuffers::Drain_Rigid_Releases()
{
	std::vector<std::uint64_t> releases;
	std::vector<std::uint64_t> heldReleases;
	{
		std::lock_guard<std::mutex> lock(RigidReleaseLock);
		releases.swap(RigidReleases);
		heldReleases.swap(HeldReleases);
	}
	for (const std::uint64_t serial : releases)
	{
		Rigid.Release(serial);
		RigidHashes.erase(serial);
		RigidCopies.erase(serial);
	}
	for (const std::uint64_t serial : heldReleases)
	{
		Held.Release(serial);
		HeldCopies.erase(serial);
	}
}

bool W3DLayerBuffers::Held_Prepare(std::uint64_t serial, std::uint64_t generation, const char *name, const void *vertices,
	std::uint32_t vertexBytes, const void *indices, std::uint32_t indexBytes)
{
	if (!InFrame)
	{
		++HeldFrame.outsideFrame;
		return false;
	}
	Drain_Rigid_Releases();
	const Render::HeldWrite write = Held.Write(serial, generation, vertices, vertexBytes, indices, indexBytes);
	bool held = false;
	switch (write.result)
	{
	case Render::HeldWriteResult::Created:
		++HeldFrame.created;
		held = true;
		break;
	case Render::HeldWriteResult::Same:
		++HeldFrame.same;
		held = true;
		break;
	case Render::HeldWriteResult::Replaced:
		++HeldFrame.replaced;
		held = true;
		break;
	case Render::HeldWriteResult::Fallback:
		++HeldFrame.fallback;
		break;
	case Render::HeldWriteResult::Failed:
		++HeldFrame.failed;
		break;
	}
	if (CountWriters &&
		(write.result == Render::HeldWriteResult::Replaced || write.result == Render::HeldWriteResult::Fallback))
		std::fprintf(stderr, "TEST layer-held-refill frame=%u name=%s serial=%llu generation=%llu bytes=%u result=%s\n", Frame,
			name, static_cast<unsigned long long>(serial), static_cast<unsigned long long>(generation), vertexBytes + indexBytes,
			write.result == Render::HeldWriteResult::Replaced ? "replaced" : "fallback");
	if (held && TextureAudit::Wanted(Frame))
	{
		W3DLayerRigidCopy &copy = HeldCopies[serial];
		copy.mesh = name;
		const auto *vertexData = static_cast<const std::uint8_t *>(vertices);
		const auto *indexData = static_cast<const std::uint8_t *>(indices);
		copy.vertices.assign(vertexData, vertexData + vertexBytes);
		copy.indices.assign(indexData, indexData + indexBytes);
	}
	return held;
}

void W3DLayerBuffers::Held_Drawn(std::uint64_t serial, const char *name, std::uint64_t bytes)
{
	Held.Mark_Drawn(serial);
	++HeldFrame.draws;
	HeldFrame.drawnBytes += bytes;
	HeldFrame.meshes.insert(serial);
	if (CountWriters)
		Count_Writer(std::string(name) + "-held", "held", bytes);
}

void W3DLayerBuffers::Held_Released(std::uint64_t serial)
{
	std::lock_guard<std::mutex> lock(RigidReleaseLock);
	HeldReleases.push_back(serial);
}

void W3DLayerBuffers::Audit_Held(unsigned frame)
{
	std::uint64_t checked = 0;
	std::uint64_t matched = 0;
	std::uint64_t mismatched = 0;
	std::uint64_t readbackFailed = 0;
	std::uint64_t bytes = 0;
	const auto read = [this](Render::BufferId buffer, std::size_t length, std::vector<std::uint8_t> &out) {
		out.assign(length, 0);
		if (length == 0)
			return true;
		const Render::ReadbackId readback = buffer ? Layer.Read_Buffer(buffer, 0, static_cast<std::uint32_t>(length)) : Render::ReadbackId{};
		const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (readback && !Layer.Readback_Ready(readback) && std::chrono::steady_clock::now() < end)
			std::this_thread::sleep_for(std::chrono::microseconds(200));
		return readback && Layer.Take_Readback(readback, out.data(), static_cast<std::uint32_t>(length));
	};
	std::vector<std::uint8_t> vertices;
	std::vector<std::uint8_t> indices;
	for (const auto &entry : HeldCopies)
	{
		const W3DLayerRigidCopy &copy = entry.second;
		if (!read(Held.Vertex_Buffer(entry.first), copy.vertices.size(), vertices) ||
			!read(Held.Index_Buffer(entry.first), copy.indices.size(), indices))
		{
			++readbackFailed;
			continue;
		}
		++checked;
		bytes += copy.vertices.size() + copy.indices.size();
		if (vertices == copy.vertices && indices == copy.indices)
			++matched;
		else
		{
			++mismatched;
			std::fprintf(stderr, "TEST held-audit-mismatch frame=%u name=%s serial=%llu vertices_equal=%d indices_equal=%d\n", frame,
				copy.mesh.c_str(), static_cast<unsigned long long>(entry.first), vertices == copy.vertices, indices == copy.indices);
		}
	}
	std::fprintf(stderr, "TEST held-audit frame=%u arrays=%zu checked=%llu matched=%llu mismatched=%llu bytes=%llu readback_failed=%llu\n",
		frame, HeldCopies.size(), static_cast<unsigned long long>(checked), static_cast<unsigned long long>(matched),
		static_cast<unsigned long long>(mismatched), static_cast<unsigned long long>(bytes),
		static_cast<unsigned long long>(readbackFailed));
	HeldCopies.clear();
}

bool W3DLayerBuffers::Rigid_Prepare(const RetailFX::RigidMeshDraw &draw)
{
	if (!InFrame)
	{
		++RigidFrame.outsideFrame;
		return false;
	}
	Drain_Rigid_Releases();
	const std::uint32_t vertexBytes = static_cast<std::uint32_t>(draw.vertices.size_bytes());
	const std::uint32_t indexBytes = static_cast<std::uint32_t>(draw.indices.size_bytes());
	if (HashWriters)
	{
		W3DLayerRigidHash &stored = RigidHashes[draw.serial];
		if (stored.frame != Frame || stored.generation != draw.generation)
		{
			const std::uint64_t hash = Content_Hash(draw.vertices.data(), vertexBytes) ^
				(Content_Hash(draw.indices.data(), indexBytes) * 0x9e3779b97f4a7c15ull);
			if (stored.generation == draw.generation && stored.hash != 0 && stored.hash != hash)
			{
				++RigidFrame.drift;
				std::fprintf(stderr, "TEST layer-rigid-drift frame=%u mesh=%s serial=%llu generation=%llu\n", Frame, draw.mesh,
					static_cast<unsigned long long>(draw.serial), static_cast<unsigned long long>(draw.generation));
			}
			stored = {draw.generation, hash, Frame};
		}
	}
	const Render::HeldWrite write =
		Rigid.Write(draw.serial, draw.generation, draw.vertices.data(), vertexBytes, draw.indices.data(), indexBytes);
	bool held = false;
	switch (write.result)
	{
	case Render::HeldWriteResult::Created:
		++RigidFrame.created;
		held = true;
		break;
	case Render::HeldWriteResult::Same:
		++RigidFrame.same;
		held = true;
		break;
	case Render::HeldWriteResult::Replaced:
		++RigidFrame.replaced;
		held = true;
		break;
	case Render::HeldWriteResult::Fallback:
		++RigidFrame.fallback;
		break;
	case Render::HeldWriteResult::Failed:
		++RigidFrame.failed;
		break;
	}
	if (CountWriters &&
		(write.result == Render::HeldWriteResult::Replaced || write.result == Render::HeldWriteResult::Fallback))
		std::fprintf(stderr, "TEST layer-rigid-refill frame=%u mesh=%s serial=%llu generation=%llu result=%s\n", Frame, draw.mesh,
			static_cast<unsigned long long>(draw.serial), static_cast<unsigned long long>(draw.generation),
			write.result == Render::HeldWriteResult::Replaced ? "replaced" : "fallback");
	if (held && TextureAudit::Wanted(Frame))
	{
		W3DLayerRigidCopy &copy = RigidCopies[draw.serial];
		copy.mesh = draw.mesh;
		const auto *vertices = reinterpret_cast<const std::uint8_t *>(draw.vertices.data());
		const auto *indices = reinterpret_cast<const std::uint8_t *>(draw.indices.data());
		copy.vertices.assign(vertices, vertices + vertexBytes);
		copy.indices.assign(indices, indices + indexBytes);
	}
	return held;
}

void W3DLayerBuffers::Rigid_Drawn(const RetailFX::RigidMeshDraw &draw)
{
	Rigid.Mark_Drawn(draw.serial);
	const std::uint64_t bytes = draw.vertices.size_bytes() + draw.indices.size_bytes();
	++RigidFrame.draws;
	RigidFrame.drawnBytes += bytes;
	RigidFrame.meshes.insert(draw.serial);
	if (CountWriters)
		Count_Writer("effect-mesh-rigid-held", "held", bytes);
}

void W3DLayerBuffers::Rigid_Temporary_Drawn(std::uint64_t bytes)
{
	++RigidFrame.temporaryDraws;
	RigidFrame.temporaryBytes += bytes;
}

void W3DLayerBuffers::Rigid_Released(std::uint64_t serial)
{
	std::lock_guard<std::mutex> lock(RigidReleaseLock);
	RigidReleases.push_back(serial);
}

void W3DLayerBuffers::Audit_Rigid(unsigned frame)
{
	std::uint64_t checked = 0;
	std::uint64_t matched = 0;
	std::uint64_t mismatched = 0;
	std::uint64_t readbackFailed = 0;
	std::uint64_t bytes = 0;
	unsigned printed = 0;
	const auto read = [this](Render::BufferId buffer, std::uint32_t length, std::vector<std::uint8_t> &out) {
		out.assign(length, 0);
		if (length == 0)
			return true;
		const Render::ReadbackId readback = buffer ? Layer.Read_Buffer(buffer, 0, length) : Render::ReadbackId{};
		const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (readback && !Layer.Readback_Ready(readback) && std::chrono::steady_clock::now() < end)
			std::this_thread::sleep_for(std::chrono::microseconds(200));
		return readback && Layer.Take_Readback(readback, out.data(), length);
	};
	std::vector<std::uint8_t> vertices;
	std::vector<std::uint8_t> indices;
	for (const auto &entry : RigidCopies)
	{
		const W3DLayerRigidCopy &copy = entry.second;
		if (!read(Rigid.Vertex_Buffer(entry.first), static_cast<std::uint32_t>(copy.vertices.size()), vertices) ||
			!read(Rigid.Index_Buffer(entry.first), static_cast<std::uint32_t>(copy.indices.size()), indices))
		{
			++readbackFailed;
			continue;
		}
		++checked;
		bytes += copy.vertices.size() + copy.indices.size();
		if (vertices == copy.vertices && indices == copy.indices)
		{
			++matched;
			continue;
		}
		++mismatched;
		if (printed < 20)
		{
			++printed;
			std::fprintf(stderr, "TEST rigid-audit-mismatch frame=%u mesh=%s serial=%llu vertices_equal=%d indices_equal=%d\n", frame,
				copy.mesh.c_str(), static_cast<unsigned long long>(entry.first), vertices == copy.vertices, indices == copy.indices);
		}
	}
	std::fprintf(stderr, "TEST rigid-audit frame=%u twins=%zu checked=%llu matched=%llu mismatched=%llu bytes=%llu readback_failed=%llu\n",
		frame, RigidCopies.size(), static_cast<unsigned long long>(checked), static_cast<unsigned long long>(matched),
		static_cast<unsigned long long>(mismatched), static_cast<unsigned long long>(bytes),
		static_cast<unsigned long long>(readbackFailed));
	RigidCopies.clear();
}

void W3DLayerBuffers::User_Pointer_Drawn(const char *writer, const UserPointerSpan *vertices, unsigned vertexSpans,
	const UserPointerSpan *indices, unsigned indexSpans)
{
	if (!CountWriters)
		return;
	const std::string name = writer != nullptr ? writer : "-";
	std::uint64_t bytes = 0;
	for (const auto &group : {std::make_pair(vertices, vertexSpans), std::make_pair(indices, indexSpans)})
		for (unsigned span = 0; span < group.second; ++span)
			bytes += group.first[span].bytes;
	W3DLayerTransientWriter &entry = Count_Writer(name, "user_pointer", bytes);
	if (HashWriters)
		for (const auto &group : {std::make_pair(vertices, vertexSpans), std::make_pair(indices, indexSpans)})
			for (unsigned span = 0; span < group.second; ++span)
				Hash_Span(name, entry, group.first[span].data, group.first[span].bytes);
}

W3DLayerTransientWriter &W3DLayerBuffers::Count_Writer(const std::string &name, const char *route, std::uint64_t bytes)
{
	W3DLayerTransientWriter &entry = FrameWriters[name];
	entry.route = route;
	entry.bytes += bytes;
	++entry.calls;
	if (TheWaterRenderObj && TheWaterRenderObj->isRenderingMirror())
	{
		W3DLayerTransientWriter &reflection = ReflectionWriters[name];
		reflection.route = route;
		reflection.bytes += bytes;
		++reflection.calls;
	}
	return entry;
}

void W3DLayerBuffers::Dynamic_Written(bool index, const void *buffer, unsigned first, unsigned bytes, const void *data,
	const void *caller)
{
	if (CountWriters)
	{
		const std::string name = Caller_Name(caller) + (index ? ".index" : ".vertex");
		W3DLayerTransientWriter &entry = Count_Writer(name, "dynamic", bytes);
		if (HashWriters)
			Hash_Span(name, entry, data, bytes);
	}
	if (!InFrame)
		++Totals.dynamicOutsideFrame;
	else
	{
		const Render::TransientAllocation copy =
			Layer.Allocate_Transient(index ? Render::BufferUsage::Index : Render::BufferUsage::Vertex, bytes);
		auto &writes = index ? DynamicIndexWrites : DynamicVertexWrites;
		writes.insert_or_assign({buffer, first}, W3DLayerDynamicWrite{copy, bytes});
		if (copy)
		{
			std::memcpy(copy.cpu, data, bytes);
			Totals.dynamicCopiedBytes += bytes;
		}
		else
			++Totals.dynamicFailed;
	}
	if (index)
	{
		++Totals.dynamicIndexWrites;
		Totals.dynamicIndexBytes += bytes;
	}
	else
	{
		++Totals.dynamicVertexWrites;
		Totals.dynamicVertexBytes += bytes;
	}
}

const W3DLayerDynamicWrite *W3DLayerBuffers::Find_Dynamic_Vertex_Write(const void *buffer, unsigned first) const
{
	const auto found = DynamicVertexWrites.find({buffer, first});
	return found == DynamicVertexWrites.end() ? nullptr : &found->second;
}

const W3DLayerDynamicWrite *W3DLayerBuffers::Find_Dynamic_Index_Write(const void *buffer, unsigned first) const
{
	const auto found = DynamicIndexWrites.find({buffer, first});
	return found == DynamicIndexWrites.end() ? nullptr : &found->second;
}

void W3DLayerBuffers::Buffer_Drawn(const void *buffer)
{
	const auto found = Twins.find(buffer);
	if (found != Twins.end())
		found->second.drawnFrame = FrameSerial;
}

const W3DLayerBufferTwin *W3DLayerBuffers::Find(const void *buffer) const
{
	const auto found = Twins.find(buffer);
	return found == Twins.end() ? nullptr : &found->second;
}

void W3DLayerBuffers::Print_Counts(unsigned frame)
{
	std::fprintf(stderr,
		"TEST layer-buffers frame=%u observed=%llu waiting=%llu created=%llu released=%llu live=%llu live_bytes=%llu dynamic=%llu "
		"failed=%llu writes=%llu written_bytes=%llu ignored_writes=%llu written_in_frame=%llu rewritten_after_drawn=%llu "
		"rewritten_overlapping=%llu rewritten_appending=%llu\n",
		frame, static_cast<unsigned long long>(Totals.observed), static_cast<unsigned long long>(Totals.waiting),
		static_cast<unsigned long long>(Totals.created), static_cast<unsigned long long>(Totals.released),
		static_cast<unsigned long long>(Totals.live), static_cast<unsigned long long>(Totals.liveBytes),
		static_cast<unsigned long long>(Totals.dynamic), static_cast<unsigned long long>(Totals.failed),
		static_cast<unsigned long long>(Totals.writes), static_cast<unsigned long long>(Totals.writtenBytes),
		static_cast<unsigned long long>(Totals.ignoredWrites), static_cast<unsigned long long>(Totals.writtenInFrame),
		static_cast<unsigned long long>(Totals.rewrittenAfterDrawn), static_cast<unsigned long long>(Totals.rewrittenOverlapping),
		static_cast<unsigned long long>(Totals.rewrittenAppending));
	const std::pair<const char *, const std::map<std::string, std::uint64_t> *> groups[] = {
		{"overlapping", &OverlappingCreators}, {"appending", &AppendingCreators}, {"in_frame", &InFrameCreators}};
	for (const auto &group : groups)
		for (const auto &creator : *group.second)
			std::fprintf(stderr, "TEST layer-buffers-creator frame=%u kind=%s creator=%s count=%llu\n", frame, group.first,
				creator.first.c_str(), static_cast<unsigned long long>(creator.second));
	for (const auto &creator : FrameInFrameCreators)
		std::fprintf(stderr, "TEST layer-buffers-frame-creator frame=%u creator=%s count=%llu\n", frame, creator.first.c_str(),
			static_cast<unsigned long long>(creator.second));
	FrameInFrameCreators.clear();
	for (const auto &writer : FrameWriters)
		std::fprintf(stderr, "TEST layer-transient-writers frame=%u writer=%s route=%s bytes=%llu calls=%llu\n", frame,
			writer.first.c_str(), writer.second.route, static_cast<unsigned long long>(writer.second.bytes),
			static_cast<unsigned long long>(writer.second.calls));
	for (const auto &writer : ReflectionWriters)
		std::fprintf(stderr, "TEST layer-transient-writers-reflection frame=%u writer=%s route=%s bytes=%llu calls=%llu\n", frame,
			writer.first.c_str(), writer.second.route, static_cast<unsigned long long>(writer.second.bytes),
			static_cast<unsigned long long>(writer.second.calls));
	ReflectionWriters.clear();
	if (HashWriters)
	{
		for (const auto &writer : FrameWriters)
			std::fprintf(stderr, "TEST layer-writer-content frame=%u writer=%s spans=%llu bytes=%llu same_spans=%llu same_bytes=%llu\n",
				frame, writer.first.c_str(), static_cast<unsigned long long>(writer.second.spans),
				static_cast<unsigned long long>(writer.second.bytes), static_cast<unsigned long long>(writer.second.sameSpans),
				static_cast<unsigned long long>(writer.second.sameBytes));
		PreviousSpanHashes = std::move(FrameSpanHashes);
		FrameSpanHashes.clear();
	}
	FrameWriters.clear();
	const Render::HeldArrayStats &held = Rigid.Stats();
	std::fprintf(stderr,
		"TEST layer-rigid-held frame=%u meshes=%zu draws=%llu drawn_bytes=%llu created=%llu same=%llu replaced=%llu fallback=%llu "
		"failed=%llu outside_frame=%llu drift=%llu temporary_draws=%llu temporary_bytes=%llu arrays=%llu held_bytes=%llu "
		"uploaded_total=%llu\n",
		frame, RigidFrame.meshes.size(), static_cast<unsigned long long>(RigidFrame.draws),
		static_cast<unsigned long long>(RigidFrame.drawnBytes), static_cast<unsigned long long>(RigidFrame.created),
		static_cast<unsigned long long>(RigidFrame.same), static_cast<unsigned long long>(RigidFrame.replaced),
		static_cast<unsigned long long>(RigidFrame.fallback), static_cast<unsigned long long>(RigidFrame.failed),
		static_cast<unsigned long long>(RigidFrame.outsideFrame), static_cast<unsigned long long>(RigidFrame.drift),
		static_cast<unsigned long long>(RigidFrame.temporaryDraws), static_cast<unsigned long long>(RigidFrame.temporaryBytes),
		static_cast<unsigned long long>(held.arrays), static_cast<unsigned long long>(held.heldBytes),
		static_cast<unsigned long long>(held.uploadedBytes));
	RigidFrame = W3DLayerRigidFrame{};
	const Render::HeldArrayStats &heldStats = Held.Stats();
	std::fprintf(stderr,
		"TEST layer-held-arrays frame=%u arrays_drawn=%zu draws=%llu drawn_bytes=%llu created=%llu same=%llu replaced=%llu "
		"fallback=%llu failed=%llu outside_frame=%llu arrays=%llu held_bytes=%llu uploaded_total=%llu\n",
		frame, HeldFrame.meshes.size(), static_cast<unsigned long long>(HeldFrame.draws),
		static_cast<unsigned long long>(HeldFrame.drawnBytes), static_cast<unsigned long long>(HeldFrame.created),
		static_cast<unsigned long long>(HeldFrame.same), static_cast<unsigned long long>(HeldFrame.replaced),
		static_cast<unsigned long long>(HeldFrame.fallback), static_cast<unsigned long long>(HeldFrame.failed),
		static_cast<unsigned long long>(HeldFrame.outsideFrame), static_cast<unsigned long long>(heldStats.arrays),
		static_cast<unsigned long long>(heldStats.heldBytes), static_cast<unsigned long long>(heldStats.uploadedBytes));
	HeldFrame = W3DLayerRigidFrame{};
	if (CountWriters)
	{
		MeshSkinRoute routes[MESH_SKIN_ROUTE_COUNT];
		MeshClass::Take_Skin_Routes(routes);
		const char *names[MESH_SKIN_ROUTE_COUNT] = {"dx8", "effect"};
		for (unsigned route = 0; route < MESH_SKIN_ROUTE_COUNT; ++route)
			std::fprintf(stderr,
				"TEST layer-skin-route frame=%u route=%s instances=%llu unique_bytes=%llu draws=%llu draw_bytes=%llu deformed=%llu "
				"cached=%llu\n",
				frame, names[route], routes[route].instances, routes[route].uniqueBytes, routes[route].draws,
				routes[route].drawBytes, routes[route].deformed, routes[route].cached);
	}
	std::fprintf(stderr,
		"TEST layer-dynamic frame=%u vertex_writes=%llu vertex_bytes=%llu index_writes=%llu index_bytes=%llu static_bytes=%llu "
		"copied_bytes=%llu outside_frame=%llu failed=%llu\n",
		frame, static_cast<unsigned long long>(Totals.dynamicVertexWrites - FrameStart.dynamicVertexWrites),
		static_cast<unsigned long long>(Totals.dynamicVertexBytes - FrameStart.dynamicVertexBytes),
		static_cast<unsigned long long>(Totals.dynamicIndexWrites - FrameStart.dynamicIndexWrites),
		static_cast<unsigned long long>(Totals.dynamicIndexBytes - FrameStart.dynamicIndexBytes),
		static_cast<unsigned long long>(Totals.writtenBytes - FrameStart.writtenBytes),
		static_cast<unsigned long long>(Totals.dynamicCopiedBytes - FrameStart.dynamicCopiedBytes),
		static_cast<unsigned long long>(Totals.dynamicOutsideFrame - FrameStart.dynamicOutsideFrame),
		static_cast<unsigned long long>(Totals.dynamicFailed - FrameStart.dynamicFailed));
	FrameStart = Totals;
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
	std::map<std::tuple<std::string, bool, std::uint32_t>, std::uint32_t> waitingGroups;
	for (const auto &entry : order)
	{
		const W3DLayerBufferTwin &twin = Twins.at(entry.second);
		++audit.buffers;
		if (!twin.id)
		{
			++audit.noTwin;
			++waitingGroups[std::make_tuple(twin.creator.empty() ? std::string("-") : twin.creator, twin.index, twin.bytes)];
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
	for (const auto &group : waitingGroups)
		std::fprintf(stderr, "TEST buffer-audit-no-twin frame=%u creator=%s kind=%s bytes=%u count=%u\n", frame,
			std::get<0>(group.first).c_str(), std::get<1>(group.first) ? "index" : "vertex", std::get<2>(group.first),
			group.second);
	Audit_Rigid(frame);
	Audit_Held(frame);
	std::fprintf(stderr,
		"TEST buffer-audit frame=%u buffers=%llu checked=%llu matched=%llu mismatched=%llu no_twin=%llu ranges=%llu bytes=%llu "
		"lock_failed=%llu readback_failed=%llu\n",
		frame, static_cast<unsigned long long>(audit.buffers), static_cast<unsigned long long>(audit.checked),
		static_cast<unsigned long long>(audit.matched), static_cast<unsigned long long>(audit.mismatched),
		static_cast<unsigned long long>(audit.noTwin), static_cast<unsigned long long>(audit.ranges),
		static_cast<unsigned long long>(audit.bytes), static_cast<unsigned long long>(audit.lockFailed),
		static_cast<unsigned long long>(audit.readbackFailed));
	return audit;
}
