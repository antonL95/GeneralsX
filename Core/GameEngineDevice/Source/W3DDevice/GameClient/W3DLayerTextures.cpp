#include "W3DDevice/GameClient/W3DLayerTextures.h"

#include "WW3D2/RenderTextureFormat.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <tuple>

#include "W3DLayerTextureTrack.inl"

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
	mirrors.emplace(texture, std::move(mirror));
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

void W3DLayerTextures::Effect_Texture_Created(IDirect3DBaseTexture9 *texture)
{
	Track_Effect_Texture(Shared, texture);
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
			"source_bytes=%llu name=%s\n",
			frame, rank + 1, target ? "target" : "sampled", mirror.pool, Render::Legacy_Format_Name(mirror.plan.sourceFormat),
			desc.width, desc.height, desc.depth, desc.levels, static_cast<unsigned long long>(mirror.plan.totalDestinationBytes),
			static_cast<unsigned long long>(mirror.plan.totalSourceBytes), mirror.name.empty() ? "-" : mirror.name.c_str());
	}
}
