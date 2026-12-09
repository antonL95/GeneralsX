#include "W3DDevice/GameClient/W3DLayerTextures.h"

#include "WW3D2/RenderTextureFormat.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <map>
#include <tuple>

#include "W3DLayerTextureTrack.inl"

static_assert(W3DLayerAllLevels == DX8TextureObserver::AllLevels);

namespace
{
struct Api8
{
	using Base = IDirect3DBaseTexture8;
	using Flat = IDirect3DTexture8;
	using Cube = IDirect3DCubeTexture8;
	using Box = IDirect3DVolumeTexture8;
	using SurfaceDesc = D3DSURFACE_DESC;
	using VolumeDesc = D3DVOLUME_DESC;
};
}

bool W3DLayerTextureState::Add(const void *texture, const Render::TextureRequest &request, W3DLayerTextureMirror &mirror)
{
	mirror.request = request;
	mirror.createdFrame = frame;
	W3DLayerTextureMirror &placed = mirrors.emplace(texture, std::move(mirror)).first->second;
	if (!mirrorAll || Create(texture, placed))
		return true;
	mirrors.erase(texture);
	return false;
}

bool W3DLayerTextureState::Create(const void *texture, W3DLayerTextureMirror &mirror)
{
	std::string error;
	if (!Render::Build_Texture_Plan(mirror.request, device->Caps(), mirror.plan, &error))
	{
		mirror.refused = true;
		Refuse(mirror.request, error);
		return false;
	}
	mirror.id = device->Create_Texture(mirror.plan.desc);
	if (!mirror.id)
	{
		mirror.refused = true;
		Refuse(mirror.request, "device refused");
		return false;
	}
	mirror.dirty = Render::DirtyRectAccumulator::From_Texture_Source(mirror.plan.desc, mirror.plan.sourceFormat);
	mirror.createdFrame = frame;
	++totals.created;
	++totals.live;
	if (mirror.request.role == Render::TextureRole::Sampled)
		Mark(texture, nullptr, W3DLayerAllLevels, 0);
	return true;
}

void W3DLayerTextureState::Forget(const void *texture)
{
	external.erase(texture);
	const auto found = mirrors.find(texture);
	if (found == mirrors.end())
		return;
	if (found->second.id)
	{
		if (device != nullptr)
			device->Release_Texture(found->second.id);
		++totals.released;
		--totals.live;
	}
	mirrors.erase(found);
}

void W3DLayerTextureState::Mark(const void *texture, const Render::TextureRegion *region, std::uint32_t level,
	std::uint32_t slice)
{
	const auto found = mirrors.find(texture);
	if (found == mirrors.end())
		return;
	W3DLayerTextureMirror &mirror = found->second;
	if (!mirror.id)
	{
		if (mirror.request.role == Render::TextureRole::Sampled)
			++totals.writes;
		return;
	}
	const Render::TextureUsage usage = mirror.plan.desc.usage;
	if (Render::Has_Usage(usage, Render::TextureUsage::ColorTarget) || Render::Has_Usage(usage, Render::TextureUsage::DepthTarget))
		return;
	++totals.writes;
	bool marked = false;
	if (region != nullptr)
		marked = mirror.dirty.Mark_Region(*region);
	else if (level == W3DLayerAllLevels)
	{
		mirror.dirty.Mark_All();
		marked = true;
	}
	else
		marked = mirror.dirty.Mark_Full_Level(level, slice);
	if (!marked)
		mirror.dirty.Mark_All();
	if (!mirror.queued)
	{
		mirror.queued = true;
		queue.push_back(texture);
	}
}

bool W3DLayerTextureState::Convert(const W3DLayerTextureMirror &mirror, const Render::TextureRegion &region,
	const void *source, std::uint32_t rowPitch, std::uint32_t slicePitch, std::vector<std::uint8_t> &staging,
	Render::SubresourceLayout &layout) const
{
	const Render::SubresourceLayout sourceLayout =
		Render::Compute_Source_Layout(mirror.plan.sourceFormat, region.width, region.height, region.depth);
	layout = Render::Compute_Destination_Layout(mirror.plan.desc.format, region.width, region.height, region.depth);
	staging.assign(layout.totalBytes, 0);
	Render::ConvertSubresourceDesc convert;
	convert.sourceFormat = mirror.plan.sourceFormat;
	convert.width = region.width;
	convert.height = region.height;
	convert.depth = region.depth;
	convert.source = source;
	convert.sourceRowPitch = rowPitch;
	convert.sourceSlicePitch = slicePitch != 0 ? slicePitch : rowPitch * sourceLayout.rowCount;
	convert.destination = staging.data();
	convert.destinationRowPitch = layout.rowBytes;
	convert.destinationSlicePitch = layout.sliceBytes;
	convert.options.supportsDepth24Stencil8 = device->Caps().depth24Stencil8;
	convert.options.supportsPacked16 = device->Caps().packed16;
	convert.options.supportsBlockCompression = device->Caps().bcTextures;
	return Render::Convert_Subresource(convert);
}

void W3DLayerTextureState::Upload(W3DLayerTextureMirror &mirror, const Render::TextureRegion &region, const void *source,
	std::uint32_t rowPitch, std::uint32_t slicePitch)
{
	std::vector<std::uint8_t> staging;
	Render::SubresourceLayout layout;
	if (!Convert(mirror, region, source, rowPitch, slicePitch, staging, layout))
	{
		++totals.failedUploads;
		return;
	}
	device->Upload_Texture(mirror.id, region, staging.data(), layout.rowBytes, layout.sliceBytes);
	++totals.uploads;
	totals.uploadedBytes += layout.totalBytes;
}

void W3DLayerTextureState::Compare(const W3DLayerTextureMirror &mirror, const std::vector<Render::TextureRegion> &regions,
	const std::vector<std::vector<std::uint8_t>> &expected, const std::vector<Render::SubresourceLayout> &layouts,
	W3DLayerTextureAudit &audit)
{
	std::vector<Render::ReadbackId> readbacks;
	readbacks.reserve(regions.size());
	for (const Render::TextureRegion &region : regions)
		readbacks.push_back(device->Read_Texture(mirror.id, region));
	bool matched = true;
	for (std::size_t index = 0; index < regions.size(); ++index)
	{
		const Render::ReadbackId readback = readbacks[index];
		const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (readback && !device->Readback_Ready(readback) && std::chrono::steady_clock::now() < end)
			std::this_thread::sleep_for(std::chrono::microseconds(200));
		std::vector<std::uint8_t> actual(layouts[index].totalBytes);
		if (!readback || !device->Take_Readback(readback, actual.data(), layouts[index].rowBytes))
		{
			++audit.readbackFailed;
			matched = false;
			continue;
		}
		++audit.subresources;
		audit.bytes += actual.size();
		std::size_t differing = 0;
		std::size_t first = actual.size();
		for (std::size_t byte = 0; byte < actual.size(); ++byte)
			if (actual[byte] != expected[index][byte])
			{
				if (differing == 0)
					first = byte;
				++differing;
			}
		if (differing == 0)
			continue;
		matched = false;
		if (audit.printed < 40)
		{
			++audit.printed;
			const Render::TextureRegion &region = regions[index];
			std::fprintf(stderr,
				"TEST texture-audit-mismatch frame=%u name=%s source=%s layer_format=%d size=%ux%ux%u level=%u slice=%u "
				"bytes=%zu differing=%zu first_offset=%zu expected=%u actual=%u created_frame=%u\n",
				audit.frame, mirror.name.empty() ? "-" : mirror.name.c_str(), Render::Legacy_Format_Name(mirror.plan.sourceFormat),
				static_cast<int>(mirror.plan.desc.format), region.width, region.height, region.depth, region.level, region.slice,
				actual.size(), differing, first, expected[index][first], actual[first], mirror.createdFrame);
		}
	}
	++audit.checked;
	if (matched)
		++audit.matched;
	else
		++audit.mismatched;
}

void W3DLayerTextureState::Refuse(const Render::TextureRequest &request, const std::string &error)
{
	++totals.refused;
	char key[200];
	std::snprintf(key, sizeof(key), "kind=%d format=%d role=%d size=%ux%ux%u %s", static_cast<int>(request.kind),
		static_cast<int>(request.legacyFormat), static_cast<int>(request.role), request.width, request.height,
		request.depth, error.c_str());
	if (refusals.insert(key).second)
		std::fprintf(stderr, "TEST layer-texture refused %s\n", key);
}

W3DLayerTextures::W3DLayerTextures(Render::Device &device)
	: Shared(std::make_shared<W3DLayerTextureState>())
{
	Shared->device = &device;
	Shared->mirrorAll = false;
	DX8Wrapper::Set_Texture_Observer(this);
}

W3DLayerTextures::~W3DLayerTextures()
{
	DX8Wrapper::Set_Texture_Observer(nullptr);
	for (const auto &entry : Shared->mirrors)
		if (entry.second.id)
			Shared->device->Release_Texture(entry.second.id);
	Shared->device = nullptr;
}

void W3DLayerTextures::Texture_Created(IDirect3DBaseTexture8 *texture)
{
	Track<Api8>(Shared, texture, false);
}

void W3DLayerTextures::Texture_Named(IDirect3DBaseTexture8 *texture, const char *name)
{
	const auto found = Shared->mirrors.find(texture);
	if (found != Shared->mirrors.end() && found->second.name.empty())
		found->second.name = name;
}

void W3DLayerTextures::Effect_Texture_Named(IDirect3DBaseTexture9 *texture, const char *name)
{
	const auto found = Shared->mirrors.find(texture);
	if (found != Shared->mirrors.end())
		found->second.name = name;
}

void W3DLayerTextures::Set_Frame(unsigned frame)
{
	Shared->frame = frame;
}

void W3DLayerTextures::Effect_Texture_Created(IDirect3DBaseTexture9 *texture)
{
	Track_Effect_Texture(Shared, texture);
}

void W3DLayerTextures::Texture_Written(IDirect3DBaseTexture8 *texture, unsigned level, unsigned face, const RECT *rect)
{
	if (rect == nullptr)
	{
		Shared->Mark(texture, nullptr, level, face);
		return;
	}
	Render::TextureRegion region;
	region.level = level;
	region.slice = face;
	region.x = static_cast<std::uint32_t>(rect->left);
	region.y = static_cast<std::uint32_t>(rect->top);
	region.width = static_cast<std::uint32_t>(rect->right - rect->left);
	region.height = static_cast<std::uint32_t>(rect->bottom - rect->top);
	Shared->Mark(texture, &region, level, face);
}

void W3DLayerTextures::Surface_Written(IDirect3DSurface8 *surface, const RECT *rect)
{
	IDirect3DTexture8 *flat = nullptr;
	if (SUCCEEDED(surface->GetContainer(IID_IDirect3DTexture8, reinterpret_cast<void **>(&flat))) && flat != nullptr)
	{
		const DWORD levels = flat->GetLevelCount();
		for (DWORD level = 0; level < levels; ++level)
		{
			IDirect3DSurface8 *candidate = nullptr;
			if (FAILED(flat->GetSurfaceLevel(level, &candidate)))
				continue;
			const bool match = candidate == surface;
			candidate->Release();
			if (match)
			{
				Texture_Written(flat, level, 0, rect);
				break;
			}
		}
		flat->Release();
		return;
	}
	IDirect3DCubeTexture8 *cube = nullptr;
	if (FAILED(surface->GetContainer(IID_IDirect3DCubeTexture8, reinterpret_cast<void **>(&cube))) || cube == nullptr)
		return;
	const DWORD levels = cube->GetLevelCount();
	for (DWORD face = 0; face < 6; ++face)
		for (DWORD level = 0; level < levels; ++level)
		{
			IDirect3DSurface8 *candidate = nullptr;
			if (FAILED(cube->GetCubeMapSurface(static_cast<D3DCUBEMAP_FACES>(face), level, &candidate)))
				continue;
			const bool match = candidate == surface;
			candidate->Release();
			if (match)
			{
				Texture_Written(cube, level, face, rect);
				cube->Release();
				return;
			}
		}
	cube->Release();
}

void W3DLayerTextures::Effect_Texture_Written(IDirect3DBaseTexture9 *texture, unsigned level)
{
	Shared->Mark(texture, nullptr, level, 0);
}

void W3DLayerTextures::Texture_Updated(IDirect3DBaseTexture8 *source, IDirect3DBaseTexture8 *destination)
{
	const auto found = Shared->mirrors.find(destination);
	if (found == Shared->mirrors.end())
		return;
	if (!found->second.id)
	{
		if (found->second.refused || !Shared->Create(destination, found->second))
			return;
		++Shared->totals.eagerUpdated;
	}
	found->second.dirty.Clear();
	found->second.dirty.Mark_All();
	++Shared->totals.writes;
	Flush_Mirror<Api8>(*Shared, source, found->second);
}

void W3DLayerTextures::Flush()
{
	std::vector<const void *> queue;
	queue.swap(Shared->queue);
	for (const void *key : queue)
	{
		const auto found = Shared->mirrors.find(key);
		if (found != Shared->mirrors.end() && found->second.queued)
			Flush_One(key, found->second);
	}
}

void W3DLayerTextures::Flush_One(const void *texture, W3DLayerTextureMirror &mirror)
{
	if (mirror.effectTexture)
		Flush_Effect_Mirror(*Shared, texture, mirror);
	else
		Flush_Mirror<Api8>(*Shared, static_cast<IDirect3DBaseTexture8 *>(const_cast<void *>(texture)), mirror);
}

Render::TextureId W3DLayerTextures::Bind(const void *texture)
{
	if (const auto external = Shared->Find_External(texture))
		return external;
	const auto found = Shared->mirrors.find(texture);
	if (found == Shared->mirrors.end())
		return {};
	W3DLayerTextureMirror &mirror = found->second;
	if (!mirror.id)
	{
		if (mirror.refused)
			return {};
		Render::Note_Creation("upload", mirror.name.c_str());
		if (!Shared->Create(texture, mirror))
			return {};
	}
	if (mirror.queued)
		Flush_One(texture, mirror);
	return mirror.id;
}

void W3DLayerTextures::Bind_All()
{
	std::vector<const void *> pending;
	for (const auto &entry : Shared->mirrors)
		if (!entry.second.id && !entry.second.refused)
			pending.push_back(entry.first);
	for (const void *texture : pending)
		Bind(texture);
}

W3DLayerTextureAudit W3DLayerTextures::Audit(unsigned frame)
{
	Flush();
	W3DLayerTextureAudit audit;
	audit.frame = frame;
	std::vector<std::pair<std::uint64_t, const void *>> order;
	order.reserve(Shared->mirrors.size());
	for (const auto &entry : Shared->mirrors)
		if (entry.second.id)
			order.emplace_back(entry.second.id.value, entry.first);
	std::sort(order.begin(), order.end());
	for (const auto &entry : order)
	{
		const W3DLayerTextureMirror &mirror = Shared->mirrors.at(entry.second);
		++audit.textures;
		const Render::TextureUsage usage = mirror.plan.desc.usage;
		if (Render::Has_Usage(usage, Render::TextureUsage::ColorTarget) || Render::Has_Usage(usage, Render::TextureUsage::DepthTarget))
		{
			++audit.targets;
			continue;
		}
		if (mirror.effectTexture)
			Audit_Effect_Mirror(*Shared, entry.second, mirror, audit);
		else
			Audit_Mirror<Api8>(*Shared, static_cast<IDirect3DBaseTexture8 *>(const_cast<void *>(entry.second)), mirror, audit);
	}
	std::fprintf(stderr,
		"TEST texture-audit frame=%u textures=%llu targets_skipped=%llu checked=%llu matched=%llu mismatched=%llu "
		"subresources=%llu bytes=%llu lock_failed=%llu readback_failed=%llu\n",
		frame, static_cast<unsigned long long>(audit.textures), static_cast<unsigned long long>(audit.targets),
		static_cast<unsigned long long>(audit.checked), static_cast<unsigned long long>(audit.matched),
		static_cast<unsigned long long>(audit.mismatched), static_cast<unsigned long long>(audit.subresources),
		static_cast<unsigned long long>(audit.bytes), static_cast<unsigned long long>(audit.lockFailed),
		static_cast<unsigned long long>(audit.readbackFailed));
	return audit;
}

const W3DLayerTextureMirror *W3DLayerTextures::Find(const void *texture) const
{
	const auto found = Shared->mirrors.find(texture);
	return found == Shared->mirrors.end() || !found->second.id ? nullptr : &found->second;
}

W3DLayerTextureTotals W3DLayerTextures::Counts() const
{
	W3DLayerTextureTotals totals = Shared->totals;
	for (const auto &entry : Shared->mirrors)
		if (entry.second.id)
			totals.liveBytes += entry.second.plan.totalDestinationBytes;
		else if (!entry.second.refused)
			++totals.pending;
	return totals;
}

void W3DLayerTextures::Print_Bytes(unsigned frame) const
{
	struct Group
	{
		std::uint64_t count = 0;
		std::uint64_t levels = 0;
		std::uint64_t layerBytes = 0;
		std::uint64_t sourceBytes = 0;
	};
	std::map<std::tuple<int, int, int, unsigned>, Group> groups;
	for (const auto &entry : Shared->mirrors)
	{
		if (!entry.second.id)
			continue;
		const Render::TexturePlan &plan = entry.second.plan;
		const bool target = Render::Has_Usage(plan.desc.usage, Render::TextureUsage::ColorTarget) ||
			Render::Has_Usage(plan.desc.usage, Render::TextureUsage::DepthTarget);
		Group &group =
			groups[{target ? 1 : 0, static_cast<int>(plan.sourceFormat), static_cast<int>(plan.desc.format), entry.second.pool}];
		++group.count;
		group.levels += plan.desc.levels;
		group.layerBytes += plan.totalDestinationBytes;
		group.sourceBytes += plan.totalSourceBytes;
	}
	for (const auto &entry : groups)
	{
		const Group &group = entry.second;
		std::fprintf(stderr,
			"TEST layer-texture-bytes frame=%u kind=%s pool=%u source=%s layer_format=%d count=%llu levels=%llu layer_bytes=%llu "
			"source_bytes=%llu\n",
			frame, std::get<0>(entry.first) ? "target" : "sampled", std::get<3>(entry.first),
			Render::Legacy_Format_Name(static_cast<Render::LegacyFormat>(std::get<1>(entry.first))), std::get<2>(entry.first),
			static_cast<unsigned long long>(group.count), static_cast<unsigned long long>(group.levels),
			static_cast<unsigned long long>(group.layerBytes), static_cast<unsigned long long>(group.sourceBytes));
	}
}

void W3DLayerTextures::Print_Largest(unsigned frame, std::size_t count) const
{
	std::vector<const W3DLayerTextureMirror *> order;
	order.reserve(Shared->mirrors.size());
	for (const auto &entry : Shared->mirrors)
		if (entry.second.id)
			order.push_back(&entry.second);
	std::sort(order.begin(), order.end(), [](const W3DLayerTextureMirror *left, const W3DLayerTextureMirror *right) {
		if (left->plan.totalDestinationBytes != right->plan.totalDestinationBytes)
			return left->plan.totalDestinationBytes > right->plan.totalDestinationBytes;
		return left->id.value < right->id.value;
	});
	if (order.size() > count)
		order.resize(count);
	for (std::size_t rank = 0; rank < order.size(); ++rank)
	{
		const W3DLayerTextureMirror &mirror = *order[rank];
		const Render::TextureDesc &desc = mirror.plan.desc;
		const bool target = Render::Has_Usage(desc.usage, Render::TextureUsage::ColorTarget) ||
			Render::Has_Usage(desc.usage, Render::TextureUsage::DepthTarget);
		std::fprintf(stderr,
			"TEST layer-texture-top frame=%u rank=%zu kind=%s pool=%u source=%s size=%ux%ux%u levels=%u layer_bytes=%llu "
			"source_bytes=%llu created_frame=%u name=%s\n",
			frame, rank + 1, target ? "target" : "sampled", mirror.pool, Render::Legacy_Format_Name(mirror.plan.sourceFormat),
			desc.width, desc.height, desc.depth, desc.levels, static_cast<unsigned long long>(mirror.plan.totalDestinationBytes),
			static_cast<unsigned long long>(mirror.plan.totalSourceBytes), mirror.createdFrame, mirror.name.empty() ? "-" : mirror.name.c_str());
	}
}
