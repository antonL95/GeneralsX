#include "W3DDevice/GameClient/W3DLayerTextures.h"

#include "WW3D2/RenderTextureFormat.h"

#include <algorithm>
#include <cstdio>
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
	std::string error;
	if (!Render::Build_Texture_Plan(request, device->Caps(), mirror.plan, &error))
	{
		Refuse(request, error);
		return false;
	}
	mirror.id = device->Create_Texture(mirror.plan.desc);
	if (!mirror.id)
	{
		Refuse(request, "device refused");
		return false;
	}
	mirror.dirty = Render::DirtyRectAccumulator::From_Texture_Source(mirror.plan.desc, mirror.plan.sourceFormat);
	mirror.createdFrame = frame;
	const bool sampledOnly = request.role == Render::TextureRole::Sampled;
	mirrors.emplace(texture, std::move(mirror));
	if (sampledOnly)
		Mark(texture, nullptr, W3DLayerAllLevels, 0);
	++totals.created;
	++totals.live;
	return true;
}

void W3DLayerTextureState::Forget(const void *texture)
{
	const auto found = mirrors.find(texture);
	if (found == mirrors.end())
		return;
	if (device != nullptr)
		device->Release_Texture(found->second.id);
	mirrors.erase(found);
	++totals.released;
	--totals.live;
}

void W3DLayerTextureState::Mark(const void *texture, const Render::TextureRegion *region, std::uint32_t level,
	std::uint32_t slice)
{
	const auto found = mirrors.find(texture);
	if (found == mirrors.end())
		return;
	W3DLayerTextureMirror &mirror = found->second;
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

void W3DLayerTextureState::Upload(W3DLayerTextureMirror &mirror, const Render::TextureRegion &region, const void *source,
	std::uint32_t rowPitch, std::uint32_t slicePitch)
{
	const Render::SubresourceLayout sourceLayout =
		Render::Compute_Source_Layout(mirror.plan.sourceFormat, region.width, region.height, region.depth);
	const Render::SubresourceLayout layout =
		Render::Compute_Destination_Layout(mirror.plan.desc.format, region.width, region.height, region.depth);
	std::vector<std::uint8_t> staging(layout.totalBytes);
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
	if (!Render::Convert_Subresource(convert))
	{
		++totals.failedUploads;
		return;
	}
	device->Upload_Texture(mirror.id, region, staging.data(), layout.rowBytes, layout.sliceBytes);
	++totals.uploads;
	totals.uploadedBytes += layout.totalBytes;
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
	DX8Wrapper::Set_Texture_Observer(this);
}

W3DLayerTextures::~W3DLayerTextures()
{
	DX8Wrapper::Set_Texture_Observer(nullptr);
	for (const auto &entry : Shared->mirrors)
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
		if (found == Shared->mirrors.end() || !found->second.queued)
			continue;
		if (found->second.effectTexture)
			Flush_Effect_Mirror(*Shared, key, found->second);
		else
			Flush_Mirror<Api8>(*Shared, static_cast<IDirect3DBaseTexture8 *>(const_cast<void *>(key)), found->second);
	}
}

const W3DLayerTextureMirror *W3DLayerTextures::Find(const void *texture) const
{
	const auto found = Shared->mirrors.find(texture);
	return found == Shared->mirrors.end() ? nullptr : &found->second;
}

W3DLayerTextureTotals W3DLayerTextures::Counts() const
{
	return Shared->totals;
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
