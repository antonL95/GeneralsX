#include "NativeResources.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

namespace NativeD3D8
{
namespace
{

constexpr std::uint32_t FormatR32F = 114u;
constexpr GUID GuidIUnknown = {0x00000000u, 0x0000u, 0x0000u, {0xC0u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x46u}};
constexpr GUID GuidResource8 = {0x1B36BB7Bu, 0x09B7u, 0x410Au, {0xB4u, 0x45u, 0x7Du, 0x14u, 0x30u, 0xD7u, 0xB3u, 0x3Fu}};
constexpr GUID GuidVertexBuffer8 = {0x8AEEEAC7u, 0x05F9u, 0x44D4u, {0xB5u, 0x91u, 0x00u, 0x0Bu, 0x0Du, 0xF1u, 0xCBu, 0x95u}};
constexpr GUID GuidVolume8 = {0xBD7349F5u, 0x14F1u, 0x42E4u, {0x9Cu, 0x79u, 0x97u, 0x23u, 0x80u, 0xDBu, 0x40u, 0xC0u}};
constexpr GUID GuidSurface8 = {0xB96EEBCAu, 0xB326u, 0x4EA5u, {0x88u, 0x2Fu, 0x2Fu, 0xF5u, 0xBAu, 0xE0u, 0x21u, 0xDDu}};
constexpr GUID GuidIndexBuffer8 = {0x0E689C9Au, 0x053Du, 0x44A0u, {0x9Du, 0x92u, 0xDBu, 0x0Eu, 0x3Du, 0x75u, 0x0Fu, 0x86u}};
constexpr GUID GuidBaseTexture8 = {0xB4211CFAu, 0x51B9u, 0x4A9Fu, {0xABu, 0x78u, 0xDBu, 0x99u, 0xB2u, 0xBBu, 0x67u, 0x8Eu}};
constexpr GUID GuidTexture8 = {0xE4CDD575u, 0x2866u, 0x4F01u, {0xB1u, 0x2Eu, 0x7Eu, 0xECu, 0xE1u, 0xECu, 0x93u, 0x58u}};
constexpr GUID GuidCubeTexture8 = {0x3EE5B968u, 0x2ACAu, 0x4C34u, {0x8Bu, 0xB5u, 0x7Eu, 0x0Cu, 0x3Du, 0x19u, 0xB7u, 0x50u}};
constexpr GUID GuidVolumeTexture8 = {0x4B8AAAFAu, 0x140Fu, 0x42BAu, {0x91u, 0x31u, 0x59u, 0x7Eu, 0xAFu, 0xAAu, 0x2Eu, 0xADu}};

bool Guid_Equals(REFGUID a, REFGUID b)
{
	return std::memcmp(&a, &b, sizeof(GUID)) == 0;
}

bool Is_Block_Format(D3DFORMAT format, std::uint32_t &blockBytes)
{
	switch (static_cast<std::uint32_t>(format))
	{
	case D3DFMT_DXT1:
		blockBytes = 8u;
		return true;
	case D3DFMT_DXT2:
	case D3DFMT_DXT3:
	case D3DFMT_DXT4:
	case D3DFMT_DXT5:
		blockBytes = 16u;
		return true;
	default:
		blockBytes = 0u;
		return false;
	}
}

std::uint32_t Bytes_Per_Pixel(D3DFORMAT format)
{
	switch (static_cast<std::uint32_t>(format))
	{
	case D3DFMT_A8:
	case D3DFMT_L8:
	case D3DFMT_P8:
	case D3DFMT_R3G3B2:
	case D3DFMT_A4L4:
		return 1u;
	case D3DFMT_R5G6B5:
	case D3DFMT_X1R5G5B5:
	case D3DFMT_A1R5G5B5:
	case D3DFMT_A4R4G4B4:
	case D3DFMT_A8R3G3B2:
	case D3DFMT_X4R4G4B4:
	case D3DFMT_A8P8:
	case D3DFMT_A8L8:
	case D3DFMT_V8U8:
	case D3DFMT_L6V5U5:
	case D3DFMT_D16:
	case D3DFMT_D16_LOCKABLE:
	case D3DFMT_D15S1:
		return 2u;
	case D3DFMT_R8G8B8:
		return 3u;
	case D3DFMT_A8R8G8B8:
	case D3DFMT_X8R8G8B8:
	case D3DFMT_X8L8V8U8:
	case D3DFMT_D24S8:
	case D3DFMT_D24X8:
	case D3DFMT_D24X4S4:
	case D3DFMT_D32:
	case FormatR32F:
	default:
		return 4u;
	}
}

void Compute_Subresource_Layout(D3DFORMAT format, std::uint32_t width, std::uint32_t height, std::uint32_t depth,
	std::uint32_t &rowPitch, std::uint32_t &slicePitch, std::uint32_t &totalBytes)
{
	std::uint32_t blockBytes = 0u;
	if (Is_Block_Format(format, blockBytes))
	{
		const std::uint32_t blocksX = std::max(1u, (width + 3u) / 4u);
		const std::uint32_t blocksY = std::max(1u, (height + 3u) / 4u);
		rowPitch = blocksX * blockBytes;
		slicePitch = rowPitch * blocksY;
	}
	else
	{
		const std::uint32_t bpp = Bytes_Per_Pixel(format);
		rowPitch = std::max(1u, width) * bpp;
		slicePitch = rowPitch * std::max(1u, height);
	}
	totalBytes = slicePitch * std::max(1u, depth);
}

std::uint32_t Compute_Level_Count(std::uint32_t width, std::uint32_t height, std::uint32_t depth, std::uint32_t requested)
{
	std::uint32_t maxLevels = 1u;
	std::uint32_t w = std::max(1u, width);
	std::uint32_t h = std::max(1u, height);
	std::uint32_t d = std::max(1u, depth);
	while (w > 1u || h > 1u || d > 1u)
	{
		w = std::max(1u, w >> 1u);
		h = std::max(1u, h >> 1u);
		d = std::max(1u, d >> 1u);
		++maxLevels;
	}
	if (requested == 0u || requested > maxLevels)
		return maxLevels;
	return requested;
}

std::size_t Rect_Offset(D3DFORMAT format, std::uint32_t rowPitch, const RECT *rect)
{
	if (rect == nullptr)
		return 0u;
	const std::uint32_t x = rect->left > 0 ? static_cast<std::uint32_t>(rect->left) : 0u;
	const std::uint32_t y = rect->top > 0 ? static_cast<std::uint32_t>(rect->top) : 0u;
	std::uint32_t blockBytes = 0u;
	if (Is_Block_Format(format, blockBytes))
		return static_cast<std::size_t>(y / 4u) * rowPitch + static_cast<std::size_t>(x / 4u) * blockBytes;
	return static_cast<std::size_t>(y) * rowPitch + static_cast<std::size_t>(x) * Bytes_Per_Pixel(format);
}

std::size_t Box_Offset(D3DFORMAT format, std::uint32_t rowPitch, std::uint32_t slicePitch, const D3DBOX *box)
{
	if (box == nullptr)
		return 0u;
	std::uint32_t blockBytes = 0u;
	const std::size_t zOff = static_cast<std::size_t>(box->Front) * slicePitch;
	if (Is_Block_Format(format, blockBytes))
		return zOff + static_cast<std::size_t>(box->Top / 4u) * rowPitch + static_cast<std::size_t>(box->Left / 4u) * blockBytes;
	return zOff + static_cast<std::size_t>(box->Top) * rowPitch + static_cast<std::size_t>(box->Left) * Bytes_Per_Pixel(format);
}

class PrivateDataStore
{
public:
	~PrivateDataStore()
	{
		for (auto &entry : Entries)
			if (entry.unknown != nullptr)
				entry.unknown->Release();
	}

	HRESULT Set(REFGUID guid, const void *data, DWORD size, DWORD flags)
	{
		Free(guid);
		Entry entry{};
		entry.guid = guid;
		if ((flags & D3DSPD_IUNKNOWN) != 0)
		{
			auto *unknown = const_cast<IUnknown *>(static_cast<const IUnknown *>(data));
			if (unknown != nullptr)
				unknown->AddRef();
			entry.unknown = unknown;
		}
		else if (data != nullptr && size > 0)
		{
			const auto *bytes = static_cast<const std::uint8_t *>(data);
			entry.bytes.assign(bytes, bytes + size);
		}
		Entries.push_back(std::move(entry));
		return D3D_OK;
	}

	HRESULT Get(REFGUID guid, void *data, DWORD *size) const
	{
		for (const auto &entry : Entries)
		{
			if (!Guid_Equals(entry.guid, guid))
				continue;
			if (entry.unknown != nullptr)
			{
				if (size == nullptr || *size < sizeof(IUnknown *))
				{
					if (size != nullptr)
						*size = sizeof(IUnknown *);
					return D3DERR_MOREDATA;
				}
				entry.unknown->AddRef();
				std::memcpy(data, &entry.unknown, sizeof(IUnknown *));
				*size = sizeof(IUnknown *);
				return D3D_OK;
			}
			const DWORD needed = static_cast<DWORD>(entry.bytes.size());
			if (size == nullptr || *size < needed)
			{
				if (size != nullptr)
					*size = needed;
				return D3DERR_MOREDATA;
			}
			if (needed > 0 && data != nullptr)
				std::memcpy(data, entry.bytes.data(), needed);
			*size = needed;
			return D3D_OK;
		}
		return D3DERR_NOTFOUND;
	}

	HRESULT Free(REFGUID guid)
	{
		for (auto it = Entries.begin(); it != Entries.end(); ++it)
		{
			if (!Guid_Equals(it->guid, guid))
				continue;
			if (it->unknown != nullptr)
				it->unknown->Release();
			Entries.erase(it);
			return D3D_OK;
		}
		return D3DERR_NOTFOUND;
	}

private:
	struct Entry
	{
		GUID guid{};
		IUnknown *unknown = nullptr;
		std::vector<std::uint8_t> bytes;
	};

	std::vector<Entry> Entries;
};

struct SurfaceLevel
{
	std::uint32_t width = 1u;
	std::uint32_t height = 1u;
	std::uint32_t depth = 1u;
	std::uint32_t rowPitch = 0u;
	std::uint32_t slicePitch = 0u;
	std::vector<std::uint8_t> data;

	void Allocate(D3DFORMAT format, std::uint32_t w, std::uint32_t h, std::uint32_t d)
	{
		width = std::max(1u, w);
		height = std::max(1u, h);
		depth = std::max(1u, d);
		std::uint32_t totalBytes = 0u;
		Compute_Subresource_Layout(format, width, height, depth, rowPitch, slicePitch, totalBytes);
		data.assign(totalBytes, 0u);
	}
};

class NativeSurface final : public IDirect3DSurface8
{
public:
	NativeSurface(IUnknown *container, REFGUID containerIid, SurfaceLevel *level, D3DFORMAT format, DWORD usage, D3DPOOL pool,
		bool owned)
		: Container(container), ContainerIid(containerIid), Level(level), Format(format), Usage(usage), Pool(pool), Owned(owned)
	{
	}

	~NativeSurface()
	{
		if (Owned)
			delete Level;
	}

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) override
	{
		if (ppvObject == nullptr)
			return E_POINTER;
		if (Guid_Equals(riid, GuidIUnknown) || Guid_Equals(riid, GuidSurface8))
		{
			*ppvObject = static_cast<IDirect3DSurface8 *>(this);
			AddRef();
			return S_OK;
		}
		*ppvObject = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override
	{
		if (Container != nullptr)
			return Container->AddRef();
		return ++RefCount;
	}

	ULONG STDMETHODCALLTYPE Release() override
	{
		if (Container != nullptr)
			return Container->Release();
		const ULONG left = --RefCount;
		if (left == 0)
			delete this;
		return left;
	}

	HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8 **ppDevice) override
	{
		if (ppDevice != nullptr)
			*ppDevice = nullptr;
		return D3DERR_NOTAVAILABLE;
	}

	HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID refguid, const void *data, DWORD data_size, DWORD flags) override
	{
		return PrivateData.Set(refguid, data, data_size, flags);
	}

	HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID refguid, void *pData, DWORD *pSizeOfData) override
	{
		return PrivateData.Get(refguid, pData, pSizeOfData);
	}

	HRESULT STDMETHODCALLTYPE FreePrivateData(REFGUID refguid) override { return PrivateData.Free(refguid); }

	HRESULT STDMETHODCALLTYPE GetContainer(REFIID riid, void **ppContainer) override
	{
		if (ppContainer == nullptr)
			return E_POINTER;
		if (Container == nullptr || !Guid_Equals(riid, ContainerIid))
		{
			*ppContainer = nullptr;
			return E_NOINTERFACE;
		}
		Container->AddRef();
		*ppContainer = Container;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE GetDesc(D3DSURFACE_DESC *pDesc) override
	{
		if (pDesc == nullptr)
			return D3DERR_INVALIDCALL;
		std::memset(pDesc, 0, sizeof(*pDesc));
		pDesc->Format = Format;
		pDesc->Type = D3DRTYPE_SURFACE;
		pDesc->Usage = Usage;
		pDesc->Pool = Pool;
		pDesc->Size = static_cast<UINT>(Level->data.size());
		pDesc->MultiSampleType = D3DMULTISAMPLE_NONE;
		pDesc->Width = Level->width;
		pDesc->Height = Level->height;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE LockRect(D3DLOCKED_RECT *locked_rect, const RECT *rect, DWORD) override
	{
		if (locked_rect == nullptr)
			return D3DERR_INVALIDCALL;
		const std::size_t offset = Rect_Offset(Format, Level->rowPitch, rect);
		locked_rect->Pitch = static_cast<INT>(Level->rowPitch);
		locked_rect->pBits = Level->data.empty() ? nullptr : Level->data.data() + offset;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE UnlockRect() override { return D3D_OK; }

private:
	std::atomic<ULONG> RefCount{1};
	IUnknown *Container = nullptr;
	GUID ContainerIid{};
	SurfaceLevel *Level = nullptr;
	D3DFORMAT Format = D3DFMT_UNKNOWN;
	DWORD Usage = 0;
	D3DPOOL Pool = D3DPOOL_MANAGED;
	bool Owned = false;
	PrivateDataStore PrivateData;
};

class NativeVolume final : public IDirect3DVolume8
{
public:
	NativeVolume(IUnknown *container, SurfaceLevel *level, D3DFORMAT format, DWORD usage, D3DPOOL pool)
		: Container(container), Level(level), Format(format), Usage(usage), Pool(pool)
	{
		if (Container != nullptr)
			Container->AddRef();
	}

	~NativeVolume()
	{
		if (Container != nullptr)
			Container->Release();
	}

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) override
	{
		if (ppvObject == nullptr)
			return E_POINTER;
		if (Guid_Equals(riid, GuidIUnknown) || Guid_Equals(riid, GuidVolume8))
		{
			*ppvObject = static_cast<IDirect3DVolume8 *>(this);
			AddRef();
			return S_OK;
		}
		*ppvObject = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override
	{
		if (Container != nullptr)
			return Container->AddRef();
		return ++RefCount;
	}

	ULONG STDMETHODCALLTYPE Release() override
	{
		if (Container != nullptr)
			return Container->Release();
		const ULONG left = --RefCount;
		if (left == 0)
			delete this;
		return left;
	}

	HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8 **ppDevice) override
	{
		if (ppDevice != nullptr)
			*ppDevice = nullptr;
		return D3DERR_NOTAVAILABLE;
	}

	HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID refguid, const void *data, DWORD data_size, DWORD flags) override
	{
		return PrivateData.Set(refguid, data, data_size, flags);
	}

	HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID refguid, void *pData, DWORD *pSizeOfData) override
	{
		return PrivateData.Get(refguid, pData, pSizeOfData);
	}

	HRESULT STDMETHODCALLTYPE FreePrivateData(REFGUID refguid) override { return PrivateData.Free(refguid); }

	HRESULT STDMETHODCALLTYPE GetContainer(REFIID riid, void **ppContainer) override
	{
		if (ppContainer == nullptr)
			return E_POINTER;
		if (Container == nullptr || !Guid_Equals(riid, GuidVolumeTexture8))
		{
			*ppContainer = nullptr;
			return E_NOINTERFACE;
		}
		Container->AddRef();
		*ppContainer = Container;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE GetDesc(D3DVOLUME_DESC *pDesc) override
	{
		if (pDesc == nullptr)
			return D3DERR_INVALIDCALL;
		std::memset(pDesc, 0, sizeof(*pDesc));
		pDesc->Format = Format;
		pDesc->Type = D3DRTYPE_VOLUME;
		pDesc->Usage = Usage;
		pDesc->Pool = Pool;
		pDesc->Size = static_cast<UINT>(Level->data.size());
		pDesc->Width = Level->width;
		pDesc->Height = Level->height;
		pDesc->Depth = Level->depth;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE LockBox(D3DLOCKED_BOX *locked_box, const D3DBOX *box, DWORD) override
	{
		if (locked_box == nullptr)
			return D3DERR_INVALIDCALL;
		const std::size_t offset = Box_Offset(Format, Level->rowPitch, Level->slicePitch, box);
		locked_box->RowPitch = static_cast<INT>(Level->rowPitch);
		locked_box->SlicePitch = static_cast<INT>(Level->slicePitch);
		locked_box->pBits = Level->data.empty() ? nullptr : Level->data.data() + offset;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE UnlockBox() override { return D3D_OK; }

private:
	std::atomic<ULONG> RefCount{1};
	IUnknown *Container = nullptr;
	SurfaceLevel *Level = nullptr;
	D3DFORMAT Format = D3DFMT_UNKNOWN;
	DWORD Usage = 0;
	D3DPOOL Pool = D3DPOOL_MANAGED;
	PrivateDataStore PrivateData;
};

class NativeTexture2D final : public IDirect3DTexture8
{
public:
	NativeTexture2D(std::uint32_t width, std::uint32_t height, std::uint32_t levelCount, DWORD usage, D3DFORMAT format,
		D3DPOOL pool)
		: Format(format), Usage(usage), Pool(pool)
	{
		const std::uint32_t count = Compute_Level_Count(width, height, 1u, levelCount);
		Levels.resize(count);
		Surfaces.reserve(count);
		for (std::uint32_t i = 0u; i < count; ++i)
		{
			Levels[i].Allocate(format, std::max(1u, width >> i), std::max(1u, height >> i), 1u);
			Surfaces.push_back(std::make_unique<NativeSurface>(this, GuidTexture8, &Levels[i], Format, Usage, Pool, false));
		}
	}

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) override
	{
		if (ppvObject == nullptr)
			return E_POINTER;
		if (Guid_Equals(riid, GuidIUnknown) || Guid_Equals(riid, GuidResource8) ||
			Guid_Equals(riid, GuidBaseTexture8) || Guid_Equals(riid, GuidTexture8))
		{
			*ppvObject = static_cast<IDirect3DTexture8 *>(this);
			AddRef();
			return S_OK;
		}
		*ppvObject = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }

	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG left = --RefCount;
		if (left == 0)
			delete this;
		return left;
	}

	HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8 **ppDevice) override
	{
		if (ppDevice != nullptr)
			*ppDevice = nullptr;
		return D3DERR_NOTAVAILABLE;
	}

	HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID refguid, const void *data, DWORD data_size, DWORD flags) override
	{
		return PrivateData.Set(refguid, data, data_size, flags);
	}

	HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID refguid, void *pData, DWORD *pSizeOfData) override
	{
		return PrivateData.Get(refguid, pData, pSizeOfData);
	}

	HRESULT STDMETHODCALLTYPE FreePrivateData(REFGUID refguid) override { return PrivateData.Free(refguid); }
	DWORD STDMETHODCALLTYPE SetPriority(DWORD PriorityNew) override
	{
		const DWORD prev = Priority;
		Priority = PriorityNew;
		return prev;
	}
	DWORD STDMETHODCALLTYPE GetPriority() override { return Priority; }
	void STDMETHODCALLTYPE PreLoad() override {}
	D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_TEXTURE; }
	DWORD STDMETHODCALLTYPE SetLOD(DWORD LODNew) override
	{
		const DWORD prev = Lod;
		Lod = LODNew;
		return prev;
	}
	DWORD STDMETHODCALLTYPE GetLOD() override { return Lod; }
	DWORD STDMETHODCALLTYPE GetLevelCount() override { return static_cast<DWORD>(Levels.size()); }

	HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT Level, D3DSURFACE_DESC *pDesc) override
	{
		if (Level >= Levels.size() || pDesc == nullptr)
			return D3DERR_INVALIDCALL;
		std::memset(pDesc, 0, sizeof(*pDesc));
		pDesc->Format = Format;
		pDesc->Type = D3DRTYPE_SURFACE;
		pDesc->Usage = Usage;
		pDesc->Pool = Pool;
		pDesc->Size = static_cast<UINT>(Levels[Level].data.size());
		pDesc->MultiSampleType = D3DMULTISAMPLE_NONE;
		pDesc->Width = Levels[Level].width;
		pDesc->Height = Levels[Level].height;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE GetSurfaceLevel(UINT Level, IDirect3DSurface8 **ppSurfaceLevel) override
	{
		if (Level >= Surfaces.size() || ppSurfaceLevel == nullptr)
			return D3DERR_INVALIDCALL;
		Surfaces[Level]->AddRef();
		*ppSurfaceLevel = Surfaces[Level].get();
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE LockRect(UINT level, D3DLOCKED_RECT *locked_rect, const RECT *rect, DWORD) override
	{
		if (level >= Levels.size() || locked_rect == nullptr)
			return D3DERR_INVALIDCALL;
		SurfaceLevel &mip = Levels[level];
		const std::size_t offset = Rect_Offset(Format, mip.rowPitch, rect);
		locked_rect->Pitch = static_cast<INT>(mip.rowPitch);
		locked_rect->pBits = mip.data.empty() ? nullptr : mip.data.data() + offset;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE UnlockRect(UINT level) override { return level < Levels.size() ? D3D_OK : D3DERR_INVALIDCALL; }
	HRESULT STDMETHODCALLTYPE AddDirtyRect(const RECT *) override { return D3D_OK; }

private:
	std::atomic<ULONG> RefCount{1};
	D3DFORMAT Format = D3DFMT_UNKNOWN;
	DWORD Usage = 0;
	D3DPOOL Pool = D3DPOOL_MANAGED;
	DWORD Priority = 0;
	DWORD Lod = 0;
	std::vector<SurfaceLevel> Levels;
	std::vector<std::unique_ptr<NativeSurface>> Surfaces;
	PrivateDataStore PrivateData;
};

class NativeCubeTexture final : public IDirect3DCubeTexture8
{
public:
	NativeCubeTexture(std::uint32_t edgeLength, std::uint32_t levelCount, DWORD usage, D3DFORMAT format, D3DPOOL pool)
		: Format(format), Usage(usage), Pool(pool), LevelCount(Compute_Level_Count(edgeLength, edgeLength, 1u, levelCount))
	{
		Faces.resize(static_cast<std::size_t>(LevelCount) * 6u);
		Surfaces.reserve(Faces.size());
		for (std::uint32_t face = 0u; face < 6u; ++face)
			for (std::uint32_t i = 0u; i < LevelCount; ++i)
			{
				const std::uint32_t edge = std::max(1u, edgeLength >> i);
				const std::size_t index = static_cast<std::size_t>(face) * LevelCount + i;
				Faces[index].Allocate(format, edge, edge, 1u);
				Surfaces.push_back(std::make_unique<NativeSurface>(this, GuidCubeTexture8, &Faces[index], Format, Usage, Pool, false));
			}
	}

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) override
	{
		if (ppvObject == nullptr)
			return E_POINTER;
		if (Guid_Equals(riid, GuidIUnknown) || Guid_Equals(riid, GuidResource8) ||
			Guid_Equals(riid, GuidBaseTexture8) || Guid_Equals(riid, GuidCubeTexture8))
		{
			*ppvObject = static_cast<IDirect3DCubeTexture8 *>(this);
			AddRef();
			return S_OK;
		}
		*ppvObject = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }

	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG left = --RefCount;
		if (left == 0)
			delete this;
		return left;
	}

	HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8 **ppDevice) override
	{
		if (ppDevice != nullptr)
			*ppDevice = nullptr;
		return D3DERR_NOTAVAILABLE;
	}

	HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID refguid, const void *data, DWORD data_size, DWORD flags) override
	{
		return PrivateData.Set(refguid, data, data_size, flags);
	}

	HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID refguid, void *pData, DWORD *pSizeOfData) override
	{
		return PrivateData.Get(refguid, pData, pSizeOfData);
	}

	HRESULT STDMETHODCALLTYPE FreePrivateData(REFGUID refguid) override { return PrivateData.Free(refguid); }
	DWORD STDMETHODCALLTYPE SetPriority(DWORD PriorityNew) override
	{
		const DWORD prev = Priority;
		Priority = PriorityNew;
		return prev;
	}
	DWORD STDMETHODCALLTYPE GetPriority() override { return Priority; }
	void STDMETHODCALLTYPE PreLoad() override {}
	D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_CUBETEXTURE; }
	DWORD STDMETHODCALLTYPE SetLOD(DWORD LODNew) override
	{
		const DWORD prev = Lod;
		Lod = LODNew;
		return prev;
	}
	DWORD STDMETHODCALLTYPE GetLOD() override { return Lod; }
	DWORD STDMETHODCALLTYPE GetLevelCount() override { return LevelCount; }

	HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT Level, D3DSURFACE_DESC *pDesc) override
	{
		if (Level >= LevelCount || pDesc == nullptr)
			return D3DERR_INVALIDCALL;
		const SurfaceLevel &mip = Faces[Level];
		std::memset(pDesc, 0, sizeof(*pDesc));
		pDesc->Format = Format;
		pDesc->Type = D3DRTYPE_SURFACE;
		pDesc->Usage = Usage;
		pDesc->Pool = Pool;
		pDesc->Size = static_cast<UINT>(mip.data.size());
		pDesc->MultiSampleType = D3DMULTISAMPLE_NONE;
		pDesc->Width = mip.width;
		pDesc->Height = mip.height;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE GetCubeMapSurface(D3DCUBEMAP_FACES FaceType, UINT Level,
		IDirect3DSurface8 **ppCubeMapSurface) override
	{
		const std::uint32_t face = static_cast<std::uint32_t>(FaceType);
		if (face >= 6u || Level >= LevelCount || ppCubeMapSurface == nullptr)
			return D3DERR_INVALIDCALL;
		const std::size_t index = static_cast<std::size_t>(face) * LevelCount + Level;
		Surfaces[index]->AddRef();
		*ppCubeMapSurface = Surfaces[index].get();
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE LockRect(D3DCUBEMAP_FACES FaceType, UINT level, D3DLOCKED_RECT *locked_rect, const RECT *rect,
		DWORD) override
	{
		const std::uint32_t face = static_cast<std::uint32_t>(FaceType);
		if (face >= 6u || level >= LevelCount || locked_rect == nullptr)
			return D3DERR_INVALIDCALL;
		SurfaceLevel &mip = Faces[face * LevelCount + level];
		const std::size_t offset = Rect_Offset(Format, mip.rowPitch, rect);
		locked_rect->Pitch = static_cast<INT>(mip.rowPitch);
		locked_rect->pBits = mip.data.empty() ? nullptr : mip.data.data() + offset;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE UnlockRect(D3DCUBEMAP_FACES FaceType, UINT level) override
	{
		return static_cast<std::uint32_t>(FaceType) < 6u && level < LevelCount ? D3D_OK : D3DERR_INVALIDCALL;
	}

	HRESULT STDMETHODCALLTYPE AddDirtyRect(D3DCUBEMAP_FACES, const RECT *) override { return D3D_OK; }

private:
	std::atomic<ULONG> RefCount{1};
	D3DFORMAT Format = D3DFMT_UNKNOWN;
	DWORD Usage = 0;
	D3DPOOL Pool = D3DPOOL_MANAGED;
	DWORD Priority = 0;
	DWORD Lod = 0;
	std::uint32_t LevelCount = 1u;
	std::vector<SurfaceLevel> Faces;
	std::vector<std::unique_ptr<NativeSurface>> Surfaces;
	PrivateDataStore PrivateData;
};

class NativeVolumeTexture final : public IDirect3DVolumeTexture8
{
public:
	NativeVolumeTexture(std::uint32_t width, std::uint32_t height, std::uint32_t depth, std::uint32_t levelCount, DWORD usage,
		D3DFORMAT format, D3DPOOL pool)
		: Format(format), Usage(usage), Pool(pool)
	{
		const std::uint32_t count = Compute_Level_Count(width, height, depth, levelCount);
		Levels.resize(count);
		for (std::uint32_t i = 0u; i < count; ++i)
			Levels[i].Allocate(format, std::max(1u, width >> i), std::max(1u, height >> i), std::max(1u, depth >> i));
	}

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) override
	{
		if (ppvObject == nullptr)
			return E_POINTER;
		if (Guid_Equals(riid, GuidIUnknown) || Guid_Equals(riid, GuidResource8) ||
			Guid_Equals(riid, GuidBaseTexture8) || Guid_Equals(riid, GuidVolumeTexture8))
		{
			*ppvObject = static_cast<IDirect3DVolumeTexture8 *>(this);
			AddRef();
			return S_OK;
		}
		*ppvObject = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }

	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG left = --RefCount;
		if (left == 0)
			delete this;
		return left;
	}

	HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8 **ppDevice) override
	{
		if (ppDevice != nullptr)
			*ppDevice = nullptr;
		return D3DERR_NOTAVAILABLE;
	}

	HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID refguid, const void *data, DWORD data_size, DWORD flags) override
	{
		return PrivateData.Set(refguid, data, data_size, flags);
	}

	HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID refguid, void *pData, DWORD *pSizeOfData) override
	{
		return PrivateData.Get(refguid, pData, pSizeOfData);
	}

	HRESULT STDMETHODCALLTYPE FreePrivateData(REFGUID refguid) override { return PrivateData.Free(refguid); }
	DWORD STDMETHODCALLTYPE SetPriority(DWORD PriorityNew) override
	{
		const DWORD prev = Priority;
		Priority = PriorityNew;
		return prev;
	}
	DWORD STDMETHODCALLTYPE GetPriority() override { return Priority; }
	void STDMETHODCALLTYPE PreLoad() override {}
	D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_VOLUMETEXTURE; }
	DWORD STDMETHODCALLTYPE SetLOD(DWORD LODNew) override
	{
		const DWORD prev = Lod;
		Lod = LODNew;
		return prev;
	}
	DWORD STDMETHODCALLTYPE GetLOD() override { return Lod; }
	DWORD STDMETHODCALLTYPE GetLevelCount() override { return static_cast<DWORD>(Levels.size()); }

	HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT Level, D3DVOLUME_DESC *pDesc) override
	{
		if (Level >= Levels.size() || pDesc == nullptr)
			return D3DERR_INVALIDCALL;
		const SurfaceLevel &mip = Levels[Level];
		std::memset(pDesc, 0, sizeof(*pDesc));
		pDesc->Format = Format;
		pDesc->Type = D3DRTYPE_VOLUME;
		pDesc->Usage = Usage;
		pDesc->Pool = Pool;
		pDesc->Size = static_cast<UINT>(mip.data.size());
		pDesc->Width = mip.width;
		pDesc->Height = mip.height;
		pDesc->Depth = mip.depth;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE GetVolumeLevel(UINT Level, IDirect3DVolume8 **ppVolumeLevel) override
	{
		if (Level >= Levels.size() || ppVolumeLevel == nullptr)
			return D3DERR_INVALIDCALL;
		*ppVolumeLevel = new NativeVolume(this, &Levels[Level], Format, Usage, Pool);
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE LockBox(UINT level, D3DLOCKED_BOX *locked_box, const D3DBOX *box, DWORD) override
	{
		if (level >= Levels.size() || locked_box == nullptr)
			return D3DERR_INVALIDCALL;
		SurfaceLevel &mip = Levels[level];
		const std::size_t offset = Box_Offset(Format, mip.rowPitch, mip.slicePitch, box);
		locked_box->RowPitch = static_cast<INT>(mip.rowPitch);
		locked_box->SlicePitch = static_cast<INT>(mip.slicePitch);
		locked_box->pBits = mip.data.empty() ? nullptr : mip.data.data() + offset;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE UnlockBox(UINT level) override { return level < Levels.size() ? D3D_OK : D3DERR_INVALIDCALL; }
	HRESULT STDMETHODCALLTYPE AddDirtyBox(const D3DBOX *) override { return D3D_OK; }

private:
	std::atomic<ULONG> RefCount{1};
	D3DFORMAT Format = D3DFMT_UNKNOWN;
	DWORD Usage = 0;
	D3DPOOL Pool = D3DPOOL_MANAGED;
	DWORD Priority = 0;
	DWORD Lod = 0;
	std::vector<SurfaceLevel> Levels;
	std::vector<std::unique_ptr<NativeSurface>> Surfaces;
	PrivateDataStore PrivateData;
};

class NativeVertexBuffer final : public IDirect3DVertexBuffer8
{
public:
	NativeVertexBuffer(std::uint32_t length, DWORD usage, DWORD fvf, D3DPOOL pool)
		: Usage(usage), Fvf(fvf), Pool(pool), Data(length, 0u)
	{
	}

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) override
	{
		if (ppvObject == nullptr)
			return E_POINTER;
		if (Guid_Equals(riid, GuidIUnknown) || Guid_Equals(riid, GuidResource8) ||
			Guid_Equals(riid, GuidVertexBuffer8))
		{
			*ppvObject = static_cast<IDirect3DVertexBuffer8 *>(this);
			AddRef();
			return S_OK;
		}
		*ppvObject = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }

	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG left = --RefCount;
		if (left == 0)
			delete this;
		return left;
	}

	HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8 **ppDevice) override
	{
		if (ppDevice != nullptr)
			*ppDevice = nullptr;
		return D3DERR_NOTAVAILABLE;
	}

	HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID refguid, const void *data, DWORD data_size, DWORD flags) override
	{
		return PrivateData.Set(refguid, data, data_size, flags);
	}

	HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID refguid, void *pData, DWORD *pSizeOfData) override
	{
		return PrivateData.Get(refguid, pData, pSizeOfData);
	}

	HRESULT STDMETHODCALLTYPE FreePrivateData(REFGUID refguid) override { return PrivateData.Free(refguid); }
	DWORD STDMETHODCALLTYPE SetPriority(DWORD PriorityNew) override
	{
		const DWORD prev = Priority;
		Priority = PriorityNew;
		return prev;
	}
	DWORD STDMETHODCALLTYPE GetPriority() override { return Priority; }
	void STDMETHODCALLTYPE PreLoad() override {}
	D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_VERTEXBUFFER; }

	HRESULT STDMETHODCALLTYPE Lock(UINT OffsetToLock, UINT SizeToLock, BYTE **ppbData, DWORD) override
	{
		if (ppbData == nullptr || OffsetToLock > Data.size() || SizeToLock > Data.size() - OffsetToLock)
			return D3DERR_INVALIDCALL;
		*ppbData = Data.empty() ? nullptr : Data.data() + OffsetToLock;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE Unlock() override { return D3D_OK; }

	HRESULT STDMETHODCALLTYPE GetDesc(D3DVERTEXBUFFER_DESC *pDesc) override
	{
		if (pDesc == nullptr)
			return D3DERR_INVALIDCALL;
		std::memset(pDesc, 0, sizeof(*pDesc));
		pDesc->Format = D3DFMT_VERTEXDATA;
		pDesc->Type = D3DRTYPE_VERTEXBUFFER;
		pDesc->Usage = Usage;
		pDesc->Pool = Pool;
		pDesc->Size = static_cast<UINT>(Data.size());
		pDesc->FVF = Fvf;
		return D3D_OK;
	}

private:
	std::atomic<ULONG> RefCount{1};
	DWORD Usage = 0;
	DWORD Fvf = 0;
	D3DPOOL Pool = D3DPOOL_MANAGED;
	DWORD Priority = 0;
	std::vector<std::uint8_t> Data;
	PrivateDataStore PrivateData;
};

class NativeIndexBuffer final : public IDirect3DIndexBuffer8
{
public:
	NativeIndexBuffer(std::uint32_t length, DWORD usage, D3DFORMAT format, D3DPOOL pool)
		: Usage(usage), Format(format), Pool(pool), Data(length, 0u)
	{
	}

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) override
	{
		if (ppvObject == nullptr)
			return E_POINTER;
		if (Guid_Equals(riid, GuidIUnknown) || Guid_Equals(riid, GuidResource8) ||
			Guid_Equals(riid, GuidIndexBuffer8))
		{
			*ppvObject = static_cast<IDirect3DIndexBuffer8 *>(this);
			AddRef();
			return S_OK;
		}
		*ppvObject = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }

	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG left = --RefCount;
		if (left == 0)
			delete this;
		return left;
	}

	HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8 **ppDevice) override
	{
		if (ppDevice != nullptr)
			*ppDevice = nullptr;
		return D3DERR_NOTAVAILABLE;
	}

	HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID refguid, const void *data, DWORD data_size, DWORD flags) override
	{
		return PrivateData.Set(refguid, data, data_size, flags);
	}

	HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID refguid, void *pData, DWORD *pSizeOfData) override
	{
		return PrivateData.Get(refguid, pData, pSizeOfData);
	}

	HRESULT STDMETHODCALLTYPE FreePrivateData(REFGUID refguid) override { return PrivateData.Free(refguid); }
	DWORD STDMETHODCALLTYPE SetPriority(DWORD PriorityNew) override
	{
		const DWORD prev = Priority;
		Priority = PriorityNew;
		return prev;
	}
	DWORD STDMETHODCALLTYPE GetPriority() override { return Priority; }
	void STDMETHODCALLTYPE PreLoad() override {}
	D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_INDEXBUFFER; }

	HRESULT STDMETHODCALLTYPE Lock(UINT OffsetToLock, UINT SizeToLock, BYTE **ppbData, DWORD) override
	{
		if (ppbData == nullptr || OffsetToLock > Data.size() || SizeToLock > Data.size() - OffsetToLock)
			return D3DERR_INVALIDCALL;
		*ppbData = Data.empty() ? nullptr : Data.data() + OffsetToLock;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE Unlock() override { return D3D_OK; }

	HRESULT STDMETHODCALLTYPE GetDesc(D3DINDEXBUFFER_DESC *pDesc) override
	{
		if (pDesc == nullptr)
			return D3DERR_INVALIDCALL;
		std::memset(pDesc, 0, sizeof(*pDesc));
		pDesc->Format = Format;
		pDesc->Type = D3DRTYPE_INDEXBUFFER;
		pDesc->Usage = Usage;
		pDesc->Pool = Pool;
		pDesc->Size = static_cast<UINT>(Data.size());
		return D3D_OK;
	}

private:
	std::atomic<ULONG> RefCount{1};
	DWORD Usage = 0;
	D3DFORMAT Format = D3DFMT_INDEX16;
	D3DPOOL Pool = D3DPOOL_MANAGED;
	DWORD Priority = 0;
	std::vector<std::uint8_t> Data;
	PrivateDataStore PrivateData;
};

void Copy_Surface_Rows(const void *srcBits, std::uint32_t srcPitch, void *dstBits, std::uint32_t dstPitch, D3DFORMAT format,
	std::uint32_t width, std::uint32_t height)
{
	std::uint32_t rowBytes = 0u;
	std::uint32_t sliceBytes = 0u;
	std::uint32_t totalBytes = 0u;
	Compute_Subresource_Layout(format, width, height, 1u, rowBytes, sliceBytes, totalBytes);
	const std::uint32_t rows = rowBytes > 0u ? sliceBytes / rowBytes : 0u;
	const auto *src = static_cast<const std::uint8_t *>(srcBits);
	auto *dst = static_cast<std::uint8_t *>(dstBits);
	for (std::uint32_t y = 0u; y < rows; ++y)
		std::memcpy(dst + static_cast<std::size_t>(y) * dstPitch, src + static_cast<std::size_t>(y) * srcPitch, rowBytes);
}

void Fill_Default_Caps(D3DCAPS8 &caps)
{
	std::memset(&caps, 0, sizeof(caps));
	caps.DeviceType = D3DDEVTYPE_HAL;
	caps.AdapterOrdinal = 0;
	caps.Caps = D3DCAPS_READ_SCANLINE;
	caps.Caps2 = D3DCAPS2_FULLSCREENGAMMA | D3DCAPS2_DYNAMICTEXTURES;
	caps.DevCaps = D3DDEVCAPS_EXECUTESYSTEMMEMORY | D3DDEVCAPS_EXECUTEVIDEOMEMORY | D3DDEVCAPS_TLVERTEXSYSTEMMEMORY |
		D3DDEVCAPS_TLVERTEXVIDEOMEMORY | D3DDEVCAPS_TEXTUREVIDEOMEMORY | D3DDEVCAPS_DRAWPRIMTLVERTEX |
		D3DDEVCAPS_CANRENDERAFTERFLIP | D3DDEVCAPS_DRAWPRIMITIVES2 | D3DDEVCAPS_DRAWPRIMITIVES2EX |
		D3DDEVCAPS_HWTRANSFORMANDLIGHT | D3DDEVCAPS_HWRASTERIZATION | D3DDEVCAPS_PUREDEVICE;
	caps.PrimitiveMiscCaps = D3DPMISCCAPS_MASKZ | D3DPMISCCAPS_CULLNONE | D3DPMISCCAPS_CULLCW | D3DPMISCCAPS_CULLCCW |
		D3DPMISCCAPS_COLORWRITEENABLE | D3DPMISCCAPS_TSSARGTEMP | D3DPMISCCAPS_BLENDOP;
	caps.RasterCaps = D3DPRASTERCAPS_DITHER | D3DPRASTERCAPS_ZTEST | D3DPRASTERCAPS_FOGVERTEX | D3DPRASTERCAPS_FOGTABLE |
		D3DPRASTERCAPS_MIPMAPLODBIAS | D3DPRASTERCAPS_ZBIAS | D3DPRASTERCAPS_ANISOTROPY | D3DPRASTERCAPS_WFOG |
		D3DPRASTERCAPS_ZFOG;
	caps.ZCmpCaps = 0xFFu;
	caps.SrcBlendCaps = 0x1FFFu;
	caps.DestBlendCaps = 0x1FFFu;
	caps.AlphaCmpCaps = 0xFFu;
	caps.ShadeCaps = D3DPSHADECAPS_COLORGOURAUDRGB | D3DPSHADECAPS_SPECULARGOURAUDRGB | D3DPSHADECAPS_ALPHAGOURAUDBLEND |
		D3DPSHADECAPS_FOGGOURAUD;
	caps.TextureCaps = D3DPTEXTURECAPS_PERSPECTIVE | D3DPTEXTURECAPS_ALPHA | D3DPTEXTURECAPS_TEXREPEATNOTSCALEDBYSIZE |
		D3DPTEXTURECAPS_CUBEMAP | D3DPTEXTURECAPS_VOLUMEMAP | D3DPTEXTURECAPS_PROJECTED | D3DPTEXTURECAPS_MIPMAP |
		D3DPTEXTURECAPS_MIPVOLUMEMAP | D3DPTEXTURECAPS_MIPCUBEMAP;
	caps.TextureFilterCaps = D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MINFANISOTROPIC |
		D3DPTFILTERCAPS_MIPFPOINT | D3DPTFILTERCAPS_MIPFLINEAR | D3DPTFILTERCAPS_MAGFPOINT | D3DPTFILTERCAPS_MAGFLINEAR |
		D3DPTFILTERCAPS_MAGFANISOTROPIC;
	caps.CubeTextureFilterCaps = caps.TextureFilterCaps;
	caps.VolumeTextureFilterCaps = caps.TextureFilterCaps;
	caps.TextureAddressCaps = D3DPTADDRESSCAPS_WRAP | D3DPTADDRESSCAPS_MIRROR | D3DPTADDRESSCAPS_CLAMP |
		D3DPTADDRESSCAPS_BORDER | D3DPTADDRESSCAPS_INDEPENDENTUV;
	caps.VolumeTextureAddressCaps = caps.TextureAddressCaps;
	caps.MaxTextureWidth = 16384;
	caps.MaxTextureHeight = 16384;
	caps.MaxVolumeExtent = 2048;
	caps.MaxTextureRepeat = 8192;
	caps.MaxTextureAspectRatio = 16384;
	caps.MaxAnisotropy = 16;
	caps.MaxVertexW = 1.0e10f;
	caps.GuardBandLeft = -8192.0f;
	caps.GuardBandTop = -8192.0f;
	caps.GuardBandRight = 8192.0f;
	caps.GuardBandBottom = 8192.0f;
	caps.StencilCaps = D3DSTENCILCAPS_KEEP | D3DSTENCILCAPS_ZERO | D3DSTENCILCAPS_REPLACE | D3DSTENCILCAPS_INCRSAT |
		D3DSTENCILCAPS_DECRSAT | D3DSTENCILCAPS_INVERT | D3DSTENCILCAPS_INCR | D3DSTENCILCAPS_DECR;
	caps.FVFCaps = D3DFVFCAPS_TEXCOORDCOUNTMASK | D3DFVFCAPS_DONOTSTRIPELEMENTS | D3DFVFCAPS_PSIZE;
	caps.TextureOpCaps = 0x3FFFFFFu;
	caps.MaxTextureBlendStages = 8;
	caps.MaxSimultaneousTextures = 8;
	caps.VertexProcessingCaps = D3DVTXPCAPS_TEXGEN | D3DVTXPCAPS_MATERIALSOURCE7 | D3DVTXPCAPS_DIRECTIONALLIGHTS |
		D3DVTXPCAPS_POSITIONALLIGHTS | D3DVTXPCAPS_LOCALVIEWER;
	caps.MaxActiveLights = 8;
	caps.MaxUserClipPlanes = 6;
	caps.MaxVertexBlendMatrices = 4;
	caps.MaxVertexBlendMatrixIndex = 255;
	caps.MaxPointSize = 256.0f;
	caps.MaxPrimitiveCount = 0x00FFFFFFu;
	caps.MaxVertexIndex = 0x00FFFFFFu;
	caps.MaxStreams = 16;
	caps.MaxStreamStride = 2048;
	caps.VertexShaderVersion = D3DVS_VERSION(1, 1);
	caps.MaxVertexShaderConst = 256;
	caps.PixelShaderVersion = D3DPS_VERSION(2, 0);
	caps.MaxPixelShaderValue = 16.0f;
}

D3DMATRIX Identity_Matrix()
{
	D3DMATRIX m{};
	m._11 = 1.0f;
	m._22 = 1.0f;
	m._33 = 1.0f;
	m._44 = 1.0f;
	return m;
}

constexpr std::array<std::pair<UINT, UINT>, 10> DefaultModes = {{
	{800, 600},
	{1024, 768},
	{1280, 720},
	{1280, 800},
	{1280, 1024},
	{1440, 900},
	{1600, 900},
	{1920, 1080},
	{2560, 1440},
	{3840, 2160}
}};

class NativeD3D8Device final : public IDirect3DDevice8
{
public:
	NativeD3D8Device(IDirect3D8 *owner, const D3DPRESENT_PARAMETERS *params) : Owner(owner)
	{
		if (Owner != nullptr)
			Owner->AddRef();
		const std::uint32_t w = params != nullptr && params->BackBufferWidth > 0 ? params->BackBufferWidth : 1024u;
		const std::uint32_t h = params != nullptr && params->BackBufferHeight > 0 ? params->BackBufferHeight : 768u;
		const D3DFORMAT fmt = params != nullptr && params->BackBufferFormat != D3DFMT_UNKNOWN ? params->BackBufferFormat : D3DFMT_X8R8G8B8;
		Init_Backbuffers(w, h, fmt);
		Transforms[static_cast<DWORD>(D3DTS_WORLD)] = Identity_Matrix();
		Transforms[static_cast<DWORD>(D3DTS_VIEW)] = Identity_Matrix();
		Transforms[static_cast<DWORD>(D3DTS_PROJECTION)] = Identity_Matrix();
		RenderStates[static_cast<DWORD>(D3DRS_ZENABLE)] = D3DZB_TRUE;
		RenderStates[static_cast<DWORD>(D3DRS_FILLMODE)] = D3DFILL_SOLID;
		RenderStates[static_cast<DWORD>(D3DRS_SHADEMODE)] = D3DSHADE_GOURAUD;
		RenderStates[static_cast<DWORD>(D3DRS_ZWRITEENABLE)] = TRUE;
		RenderStates[static_cast<DWORD>(D3DRS_ALPHATESTENABLE)] = FALSE;
		RenderStates[static_cast<DWORD>(D3DRS_SRCBLEND)] = D3DBLEND_ONE;
		RenderStates[static_cast<DWORD>(D3DRS_DESTBLEND)] = D3DBLEND_ZERO;
		RenderStates[static_cast<DWORD>(D3DRS_CULLMODE)] = D3DCULL_CCW;
		RenderStates[static_cast<DWORD>(D3DRS_ZFUNC)] = D3DCMP_LESSEQUAL;
		RenderStates[static_cast<DWORD>(D3DRS_ALPHAFUNC)] = D3DCMP_ALWAYS;
		RenderStates[static_cast<DWORD>(D3DRS_FOGENABLE)] = FALSE;
		RenderStates[static_cast<DWORD>(D3DRS_FOGEND)] = 0x3f800000u;
		RenderStates[static_cast<DWORD>(D3DRS_LIGHTING)] = TRUE;
		RenderStates[static_cast<DWORD>(D3DRS_COLORWRITEENABLE)] = 0xFu;
	}

	~NativeD3D8Device()
	{
		Release_Targets();
		if (Owner != nullptr)
			Owner->Release();
	}

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) override
	{
		if (ppvObject == nullptr)
			return E_POINTER;
		if (Guid_Equals(riid, GuidIUnknown))
		{
			*ppvObject = static_cast<IDirect3DDevice8 *>(this);
			AddRef();
			return S_OK;
		}
		*ppvObject = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }
	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG left = --RefCount;
		if (left == 0)
			delete this;
		return left;
	}

	HRESULT STDMETHODCALLTYPE TestCooperativeLevel() override { return D3D_OK; }
	UINT STDMETHODCALLTYPE GetAvailableTextureMem() override { return 512u * 1024u * 1024u; }
	HRESULT STDMETHODCALLTYPE ResourceManagerDiscardBytes(DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetDirect3D(IDirect3D8 **ppD3D8) override
	{
		if (ppD3D8 == nullptr)
			return D3DERR_INVALIDCALL;
		*ppD3D8 = Owner;
		if (Owner != nullptr)
			Owner->AddRef();
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetDeviceCaps(D3DCAPS8 *pCaps) override
	{
		if (pCaps == nullptr)
			return D3DERR_INVALIDCALL;
		Fill_Default_Caps(*pCaps);
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetDisplayMode(D3DDISPLAYMODE *pMode) override
	{
		if (pMode == nullptr)
			return D3DERR_INVALIDCALL;
		pMode->Width = BackWidth;
		pMode->Height = BackHeight;
		pMode->RefreshRate = 60;
		pMode->Format = BackFormat;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS *pParameters) override
	{
		if (pParameters == nullptr)
			return D3DERR_INVALIDCALL;
		std::memset(pParameters, 0, sizeof(*pParameters));
		pParameters->DeviceType = D3DDEVTYPE_HAL;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetCursorProperties(UINT, UINT, IDirect3DSurface8 *) override { return D3D_OK; }
	void STDMETHODCALLTYPE SetCursorPosition(UINT, UINT, DWORD) override {}
	WINBOOL STDMETHODCALLTYPE ShowCursor(WINBOOL) override { return FALSE; }
	HRESULT STDMETHODCALLTYPE CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS *, IDirect3DSwapChain8 **pSwapChain) override
	{
		if (pSwapChain != nullptr)
			*pSwapChain = nullptr;
		return D3DERR_NOTAVAILABLE;
	}
	HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS *pPresentationParameters) override
	{
		if (pPresentationParameters != nullptr)
		{
			const std::uint32_t w = pPresentationParameters->BackBufferWidth > 0 ? pPresentationParameters->BackBufferWidth : BackWidth;
			const std::uint32_t h = pPresentationParameters->BackBufferHeight > 0 ? pPresentationParameters->BackBufferHeight : BackHeight;
			const D3DFORMAT fmt = pPresentationParameters->BackBufferFormat != D3DFMT_UNKNOWN ? pPresentationParameters->BackBufferFormat : BackFormat;
			Init_Backbuffers(w, h, fmt);
		}
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE Present(const RECT *, const RECT *, HWND, const RGNDATA *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT, D3DBACKBUFFER_TYPE, IDirect3DSurface8 **ppBackBuffer) override
	{
		if (ppBackBuffer == nullptr)
			return D3DERR_INVALIDCALL;
		*ppBackBuffer = BackBuffer;
		if (BackBuffer != nullptr)
			BackBuffer->AddRef();
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetRasterStatus(D3DRASTER_STATUS *pRasterStatus) override
	{
		if (pRasterStatus != nullptr)
			std::memset(pRasterStatus, 0, sizeof(*pRasterStatus));
		return D3D_OK;
	}
	void STDMETHODCALLTYPE SetGammaRamp(DWORD, const D3DGAMMARAMP *ramp) override
	{
		if (ramp != nullptr)
			GammaRamp = *ramp;
	}
	void STDMETHODCALLTYPE GetGammaRamp(D3DGAMMARAMP *pRamp) override
	{
		if (pRamp != nullptr)
			*pRamp = GammaRamp;
	}
	HRESULT STDMETHODCALLTYPE CreateTexture(UINT Width, UINT Height, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool,
		IDirect3DTexture8 **ppTexture) override
	{
		if (ppTexture == nullptr)
			return D3DERR_INVALIDCALL;
		*ppTexture = Create_Texture2D(Width, Height, Levels, Usage, Format, Pool);
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CreateVolumeTexture(UINT Width, UINT Height, UINT Depth, UINT Levels, DWORD Usage, D3DFORMAT Format,
		D3DPOOL Pool, IDirect3DVolumeTexture8 **ppVolumeTexture) override
	{
		if (ppVolumeTexture == nullptr)
			return D3DERR_INVALIDCALL;
		*ppVolumeTexture = Create_Volume_Texture(Width, Height, Depth, Levels, Usage, Format, Pool);
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CreateCubeTexture(UINT EdgeLength, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool,
		IDirect3DCubeTexture8 **ppCubeTexture) override
	{
		if (ppCubeTexture == nullptr)
			return D3DERR_INVALIDCALL;
		*ppCubeTexture = Create_Cube_Texture(EdgeLength, Levels, Usage, Format, Pool);
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CreateVertexBuffer(UINT Length, DWORD Usage, DWORD FVF, D3DPOOL Pool,
		IDirect3DVertexBuffer8 **ppVertexBuffer) override
	{
		if (ppVertexBuffer == nullptr)
			return D3DERR_INVALIDCALL;
		*ppVertexBuffer = Create_Vertex_Buffer(Length, Usage, FVF, Pool);
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CreateIndexBuffer(UINT Length, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool,
		IDirect3DIndexBuffer8 **ppIndexBuffer) override
	{
		if (ppIndexBuffer == nullptr)
			return D3DERR_INVALIDCALL;
		*ppIndexBuffer = Create_Index_Buffer(Length, Usage, Format, Pool);
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CreateRenderTarget(UINT Width, UINT Height, D3DFORMAT Format, D3DMULTISAMPLE_TYPE, WINBOOL,
		IDirect3DSurface8 **ppSurface) override
	{
		if (ppSurface == nullptr)
			return D3DERR_INVALIDCALL;
		*ppSurface = Create_Surface(Width, Height, Format);
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CreateDepthStencilSurface(UINT Width, UINT Height, D3DFORMAT Format, D3DMULTISAMPLE_TYPE,
		IDirect3DSurface8 **ppSurface) override
	{
		if (ppSurface == nullptr)
			return D3DERR_INVALIDCALL;
		*ppSurface = Create_Surface(Width, Height, Format);
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CreateImageSurface(UINT Width, UINT Height, D3DFORMAT Format, IDirect3DSurface8 **ppSurface) override
	{
		if (ppSurface == nullptr)
			return D3DERR_INVALIDCALL;
		*ppSurface = Create_Surface(Width, Height, Format);
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CopyRects(IDirect3DSurface8 *src_surface, const RECT *src_rects, UINT rect_count,
		IDirect3DSurface8 *dst_surface, const POINT *dst_points) override
	{
		if (src_surface == nullptr || dst_surface == nullptr)
			return D3DERR_INVALIDCALL;
		D3DSURFACE_DESC srcDesc{};
		D3DSURFACE_DESC dstDesc{};
		if (FAILED(src_surface->GetDesc(&srcDesc)) || FAILED(dst_surface->GetDesc(&dstDesc)))
			return D3DERR_INVALIDCALL;
		if (srcDesc.Format != dstDesc.Format)
			return D3DERR_INVALIDCALL;
		const UINT count = (src_rects != nullptr && rect_count > 0) ? rect_count : 1u;
		for (UINT i = 0u; i < count; ++i)
		{
			RECT sr{};
			if (src_rects != nullptr && rect_count > 0)
				sr = src_rects[i];
			else
			{
				sr.left = 0;
				sr.top = 0;
				sr.right = static_cast<LONG>(srcDesc.Width);
				sr.bottom = static_cast<LONG>(srcDesc.Height);
			}
			const std::uint32_t w = sr.right > sr.left ? static_cast<std::uint32_t>(sr.right - sr.left) : 0u;
			const std::uint32_t h = sr.bottom > sr.top ? static_cast<std::uint32_t>(sr.bottom - sr.top) : 0u;
			if (w == 0u || h == 0u)
				continue;
			RECT dr{};
			dr.left = dst_points != nullptr ? dst_points[i].x : sr.left;
			dr.top = dst_points != nullptr ? dst_points[i].y : sr.top;
			dr.right = dr.left + static_cast<LONG>(w);
			dr.bottom = dr.top + static_cast<LONG>(h);
			D3DLOCKED_RECT srcLocked{};
			D3DLOCKED_RECT dstLocked{};
			if (FAILED(src_surface->LockRect(&srcLocked, &sr, D3DLOCK_READONLY)))
				return D3DERR_INVALIDCALL;
			if (FAILED(dst_surface->LockRect(&dstLocked, &dr, 0)))
			{
				src_surface->UnlockRect();
				return D3DERR_INVALIDCALL;
			}
			Copy_Surface_Rows(srcLocked.pBits, static_cast<std::uint32_t>(srcLocked.Pitch), dstLocked.pBits,
				static_cast<std::uint32_t>(dstLocked.Pitch), srcDesc.Format, w, h);
			dst_surface->UnlockRect();
			src_surface->UnlockRect();
		}
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE UpdateTexture(IDirect3DBaseTexture8 *pSourceTexture,
		IDirect3DBaseTexture8 *pDestinationTexture) override
	{
		return Copy_Texture(pSourceTexture, pDestinationTexture);
	}
	HRESULT STDMETHODCALLTYPE GetFrontBuffer(IDirect3DSurface8 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE SetRenderTarget(IDirect3DSurface8 *pRenderTarget, IDirect3DSurface8 *pNewZStencil) override
	{
		if (pRenderTarget != nullptr)
		{
			pRenderTarget->AddRef();
			if (CurrentRenderTarget != nullptr)
				CurrentRenderTarget->Release();
			CurrentRenderTarget = pRenderTarget;
		}
		if (pNewZStencil != nullptr)
			pNewZStencil->AddRef();
		if (CurrentDepthStencil != nullptr)
			CurrentDepthStencil->Release();
		CurrentDepthStencil = pNewZStencil;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetRenderTarget(IDirect3DSurface8 **ppRenderTarget) override
	{
		if (ppRenderTarget == nullptr)
			return D3DERR_INVALIDCALL;
		*ppRenderTarget = CurrentRenderTarget;
		if (CurrentRenderTarget != nullptr)
			CurrentRenderTarget->AddRef();
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetDepthStencilSurface(IDirect3DSurface8 **ppZStencilSurface) override
	{
		if (ppZStencilSurface == nullptr)
			return D3DERR_INVALIDCALL;
		*ppZStencilSurface = CurrentDepthStencil;
		if (CurrentDepthStencil != nullptr)
			CurrentDepthStencil->AddRef();
		return CurrentDepthStencil != nullptr ? D3D_OK : D3DERR_NOTFOUND;
	}
	HRESULT STDMETHODCALLTYPE BeginScene() override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE EndScene() override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE Clear(DWORD, const D3DRECT *, DWORD, D3DCOLOR, float, DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE SetTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX *matrix) override
	{
		if (matrix != nullptr)
			Transforms[static_cast<DWORD>(state)] = *matrix;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetTransform(D3DTRANSFORMSTATETYPE State, D3DMATRIX *pMatrix) override
	{
		if (pMatrix == nullptr)
			return D3DERR_INVALIDCALL;
		const auto it = Transforms.find(static_cast<DWORD>(State));
		*pMatrix = it != Transforms.end() ? it->second : Identity_Matrix();
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE MultiplyTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX *matrix) override
	{
		if (matrix != nullptr)
			Transforms[static_cast<DWORD>(state)] = *matrix;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetViewport(const D3DVIEWPORT8 *viewport) override
	{
		if (viewport != nullptr)
			Viewport = *viewport;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetViewport(D3DVIEWPORT8 *pViewport) override
	{
		if (pViewport == nullptr)
			return D3DERR_INVALIDCALL;
		*pViewport = Viewport;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetMaterial(const D3DMATERIAL8 *material) override
	{
		if (material != nullptr)
			Material = *material;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetMaterial(D3DMATERIAL8 *pMaterial) override
	{
		if (pMaterial == nullptr)
			return D3DERR_INVALIDCALL;
		*pMaterial = Material;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetLight(DWORD index, const D3DLIGHT8 *light) override
	{
		if (light != nullptr)
			Lights[index] = *light;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetLight(DWORD Index, D3DLIGHT8 *pLight) override
	{
		if (pLight == nullptr)
			return D3DERR_INVALIDCALL;
		const auto it = Lights.find(Index);
		if (it != Lights.end())
			*pLight = it->second;
		else
			std::memset(pLight, 0, sizeof(*pLight));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE LightEnable(DWORD Index, WINBOOL Enable) override
	{
		LightEnabled[Index] = Enable;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetLightEnable(DWORD Index, WINBOOL *pEnable) override
	{
		if (pEnable == nullptr)
			return D3DERR_INVALIDCALL;
		const auto it = LightEnabled.find(Index);
		*pEnable = it != LightEnabled.end() ? it->second : FALSE;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetClipPlane(DWORD index, const float *plane) override
	{
		if (plane != nullptr && index < 6u)
			std::memcpy(ClipPlanes[index].data(), plane, sizeof(float) * 4u);
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetClipPlane(DWORD Index, float *pPlane) override
	{
		if (pPlane == nullptr || Index >= 6u)
			return D3DERR_INVALIDCALL;
		std::memcpy(pPlane, ClipPlanes[Index].data(), sizeof(float) * 4u);
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetRenderState(D3DRENDERSTATETYPE State, DWORD Value) override
	{
		RenderStates[static_cast<DWORD>(State)] = Value;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetRenderState(D3DRENDERSTATETYPE State, DWORD *pValue) override
	{
		if (pValue == nullptr)
			return D3DERR_INVALIDCALL;
		const auto it = RenderStates.find(static_cast<DWORD>(State));
		*pValue = it != RenderStates.end() ? it->second : 0;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE BeginStateBlock() override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE EndStateBlock(DWORD *pToken) override
	{
		if (pToken != nullptr)
			*pToken = ++NextHandle;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE ApplyStateBlock(DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE CaptureStateBlock(DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE DeleteStateBlock(DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE CreateStateBlock(D3DSTATEBLOCKTYPE, DWORD *pToken) override
	{
		if (pToken != nullptr)
			*pToken = ++NextHandle;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetClipStatus(const D3DCLIPSTATUS8 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetClipStatus(D3DCLIPSTATUS8 *pClipStatus) override
	{
		if (pClipStatus != nullptr)
			std::memset(pClipStatus, 0, sizeof(*pClipStatus));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetTexture(DWORD, IDirect3DBaseTexture8 **ppTexture) override
	{
		if (ppTexture != nullptr)
			*ppTexture = nullptr;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetTexture(DWORD, IDirect3DBaseTexture8 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetTextureStageState(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD *pValue) override
	{
		if (pValue == nullptr)
			return D3DERR_INVALIDCALL;
		const auto it = TextureStageStates.find((static_cast<std::uint64_t>(Stage) << 32u) | static_cast<DWORD>(Type));
		*pValue = it != TextureStageStates.end() ? it->second : 0;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetTextureStageState(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD Value) override
	{
		TextureStageStates[(static_cast<std::uint64_t>(Stage) << 32u) | static_cast<DWORD>(Type)] = Value;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE ValidateDevice(DWORD *pNumPasses) override
	{
		if (pNumPasses != nullptr)
			*pNumPasses = 1;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetInfo(DWORD, void *, DWORD) override { return S_FALSE; }
	HRESULT STDMETHODCALLTYPE SetPaletteEntries(UINT, const PALETTEENTRY *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetPaletteEntries(UINT, PALETTEENTRY *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE SetCurrentTexturePalette(UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetCurrentTexturePalette(UINT *PaletteNumber) override
	{
		if (PaletteNumber != nullptr)
			*PaletteNumber = 0;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE DrawPrimitive(D3DPRIMITIVETYPE, UINT, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE DrawIndexedPrimitive(D3DPRIMITIVETYPE, UINT, UINT, UINT, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE DrawPrimitiveUP(D3DPRIMITIVETYPE, UINT, const void *, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE, UINT, UINT, UINT, const void *, D3DFORMAT, const void *,
		UINT) override
	{
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE ProcessVertices(UINT, UINT, UINT, IDirect3DVertexBuffer8 *, DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE CreateVertexShader(const DWORD *, const DWORD *, DWORD *shader, DWORD) override
	{
		if (shader != nullptr)
			*shader = ++NextHandle;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetVertexShader(DWORD Handle) override
	{
		VertexShader = Handle;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetVertexShader(DWORD *pHandle) override
	{
		if (pHandle != nullptr)
			*pHandle = VertexShader;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE DeleteVertexShader(DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE SetVertexShaderConstant(DWORD, const void *, DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetVertexShaderConstant(DWORD, void *pConstantData, DWORD ConstantCount) override
	{
		if (pConstantData != nullptr && ConstantCount > 0)
			std::memset(pConstantData, 0, static_cast<std::size_t>(ConstantCount) * 16u);
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetVertexShaderDeclaration(DWORD, void *, DWORD *pSizeOfData) override
	{
		if (pSizeOfData != nullptr)
			*pSizeOfData = 0;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetVertexShaderFunction(DWORD, void *, DWORD *pSizeOfData) override
	{
		if (pSizeOfData != nullptr)
			*pSizeOfData = 0;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetStreamSource(UINT, IDirect3DVertexBuffer8 *, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetStreamSource(UINT, IDirect3DVertexBuffer8 **ppStreamData, UINT *pStride) override
	{
		if (ppStreamData != nullptr)
			*ppStreamData = nullptr;
		if (pStride != nullptr)
			*pStride = 0;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetIndices(IDirect3DIndexBuffer8 *, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetIndices(IDirect3DIndexBuffer8 **ppIndexData, UINT *pBaseVertexIndex) override
	{
		if (ppIndexData != nullptr)
			*ppIndexData = nullptr;
		if (pBaseVertexIndex != nullptr)
			*pBaseVertexIndex = 0;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CreatePixelShader(const DWORD *, DWORD *shader) override
	{
		if (shader != nullptr)
			*shader = ++NextHandle;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetPixelShader(DWORD Handle) override
	{
		PixelShader = Handle;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetPixelShader(DWORD *pHandle) override
	{
		if (pHandle != nullptr)
			*pHandle = PixelShader;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE DeletePixelShader(DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE SetPixelShaderConstant(DWORD, const void *, DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetPixelShaderConstant(DWORD, void *pConstantData, DWORD ConstantCount) override
	{
		if (pConstantData != nullptr && ConstantCount > 0)
			std::memset(pConstantData, 0, static_cast<std::size_t>(ConstantCount) * 16u);
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetPixelShaderFunction(DWORD, void *, DWORD *pSizeOfData) override
	{
		if (pSizeOfData != nullptr)
			*pSizeOfData = 0;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE DrawRectPatch(UINT, const float *, const D3DRECTPATCH_INFO *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE DrawTriPatch(UINT, const float *, const D3DTRIPATCH_INFO *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE DeletePatch(UINT) override { return D3D_OK; }

private:
	void Release_Targets()
	{
		if (CurrentRenderTarget != nullptr)
		{
			CurrentRenderTarget->Release();
			CurrentRenderTarget = nullptr;
		}
		if (CurrentDepthStencil != nullptr)
		{
			CurrentDepthStencil->Release();
			CurrentDepthStencil = nullptr;
		}
		if (BackBuffer != nullptr)
		{
			BackBuffer->Release();
			BackBuffer = nullptr;
		}
		if (DepthStencil != nullptr)
		{
			DepthStencil->Release();
			DepthStencil = nullptr;
		}
	}

	void Init_Backbuffers(std::uint32_t width, std::uint32_t height, D3DFORMAT format)
	{
		Release_Targets();
		BackWidth = width;
		BackHeight = height;
		BackFormat = format;
		BackBuffer = Create_Surface(width, height, format);
		DepthStencil = Create_Surface(width, height, D3DFMT_D24S8);
		CurrentRenderTarget = BackBuffer;
		CurrentRenderTarget->AddRef();
		CurrentDepthStencil = DepthStencil;
		CurrentDepthStencil->AddRef();
		Viewport.X = 0;
		Viewport.Y = 0;
		Viewport.Width = width;
		Viewport.Height = height;
		Viewport.MinZ = 0.0f;
		Viewport.MaxZ = 1.0f;
	}

	std::atomic<ULONG> RefCount{1};
	IDirect3D8 *Owner = nullptr;
	std::uint32_t BackWidth = 1024u;
	std::uint32_t BackHeight = 768u;
	D3DFORMAT BackFormat = D3DFMT_X8R8G8B8;
	IDirect3DSurface8 *BackBuffer = nullptr;
	IDirect3DSurface8 *DepthStencil = nullptr;
	IDirect3DSurface8 *CurrentRenderTarget = nullptr;
	IDirect3DSurface8 *CurrentDepthStencil = nullptr;
	D3DVIEWPORT8 Viewport{};
	D3DMATERIAL8 Material{};
	D3DGAMMARAMP GammaRamp{};
	DWORD VertexShader = 0;
	DWORD PixelShader = 0;
	DWORD NextHandle = 0;
	std::unordered_map<DWORD, D3DMATRIX> Transforms;
	std::unordered_map<DWORD, DWORD> RenderStates;
	std::unordered_map<std::uint64_t, DWORD> TextureStageStates;
	std::unordered_map<DWORD, D3DLIGHT8> Lights;
	std::unordered_map<DWORD, WINBOOL> LightEnabled;
	std::array<std::array<float, 4>, 6> ClipPlanes{};
};

class NativeD3D8Interface final : public IDirect3D8
{
public:
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) override
	{
		if (ppvObject == nullptr)
			return E_POINTER;
		if (Guid_Equals(riid, GuidIUnknown))
		{
			*ppvObject = static_cast<IDirect3D8 *>(this);
			AddRef();
			return S_OK;
		}
		*ppvObject = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }
	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG left = --RefCount;
		if (left == 0)
			delete this;
		return left;
	}

	HRESULT STDMETHODCALLTYPE RegisterSoftwareDevice(void *) override { return D3D_OK; }
	UINT STDMETHODCALLTYPE GetAdapterCount() override { return 1; }
	HRESULT STDMETHODCALLTYPE GetAdapterIdentifier(UINT, DWORD, D3DADAPTER_IDENTIFIER8 *pIdentifier) override
	{
		if (pIdentifier == nullptr)
			return D3DERR_INVALIDCALL;
		std::memset(pIdentifier, 0, sizeof(*pIdentifier));
		snprintf(pIdentifier->Driver, sizeof(pIdentifier->Driver), "%s", "NativeLayer");
		snprintf(pIdentifier->Description, sizeof(pIdentifier->Description), "%s", "Native Metal/Vulkan Layer");
		pIdentifier->VendorId = 0u;
		pIdentifier->DeviceId = 0u;
		return D3D_OK;
	}
	UINT STDMETHODCALLTYPE GetAdapterModeCount(UINT) override { return static_cast<UINT>(DefaultModes.size()); }
	HRESULT STDMETHODCALLTYPE EnumAdapterModes(UINT, UINT Mode, D3DDISPLAYMODE *pMode) override
	{
		if (pMode == nullptr || Mode >= DefaultModes.size())
			return D3DERR_INVALIDCALL;
		pMode->Width = DefaultModes[Mode].first;
		pMode->Height = DefaultModes[Mode].second;
		pMode->RefreshRate = 60;
		pMode->Format = D3DFMT_X8R8G8B8;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetAdapterDisplayMode(UINT, D3DDISPLAYMODE *pMode) override
	{
		if (pMode == nullptr)
			return D3DERR_INVALIDCALL;
		pMode->Width = 1920;
		pMode->Height = 1080;
		pMode->RefreshRate = 60;
		pMode->Format = D3DFMT_X8R8G8B8;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CheckDeviceType(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, WINBOOL) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE CheckDeviceFormat(UINT, D3DDEVTYPE, D3DFORMAT, DWORD, D3DRESOURCETYPE, D3DFORMAT CheckFormat) override
	{
		if (CheckFormat == D3DFMT_UNKNOWN || CheckFormat == D3DFMT_R8G8B8)
			return D3DERR_NOTAVAILABLE;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CheckDeviceMultiSampleType(UINT, D3DDEVTYPE, D3DFORMAT, WINBOOL,
		D3DMULTISAMPLE_TYPE MultiSampleType) override
	{
		if (MultiSampleType == D3DMULTISAMPLE_NONE || MultiSampleType == D3DMULTISAMPLE_2_SAMPLES ||
			MultiSampleType == D3DMULTISAMPLE_4_SAMPLES || MultiSampleType == D3DMULTISAMPLE_8_SAMPLES)
			return D3D_OK;
		return D3DERR_NOTAVAILABLE;
	}
	HRESULT STDMETHODCALLTYPE CheckDepthStencilMatch(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, D3DFORMAT) override
	{
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetDeviceCaps(UINT, D3DDEVTYPE, D3DCAPS8 *pCaps) override
	{
		if (pCaps == nullptr)
			return D3DERR_INVALIDCALL;
		Fill_Default_Caps(*pCaps);
		return D3D_OK;
	}
	HMONITOR STDMETHODCALLTYPE GetAdapterMonitor(UINT) override { return nullptr; }
	HRESULT STDMETHODCALLTYPE CreateDevice(UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *pPresentationParameters,
		IDirect3DDevice8 **ppReturnedDeviceInterface) override
	{
		if (ppReturnedDeviceInterface == nullptr)
			return D3DERR_INVALIDCALL;
		*ppReturnedDeviceInterface = new NativeD3D8Device(this, pPresentationParameters);
		return D3D_OK;
	}

private:
	std::atomic<ULONG> RefCount{1};
};

}

IDirect3D8 *Create_Interface()
{
	return new NativeD3D8Interface();
}

IDirect3DTexture8 *Create_Texture2D(std::uint32_t width, std::uint32_t height, std::uint32_t levels, DWORD usage,
	D3DFORMAT format, D3DPOOL pool)
{
	return new NativeTexture2D(width, height, levels, usage, format, pool);
}

IDirect3DCubeTexture8 *Create_Cube_Texture(std::uint32_t edgeLength, std::uint32_t levels, DWORD usage, D3DFORMAT format,
	D3DPOOL pool)
{
	return new NativeCubeTexture(edgeLength, levels, usage, format, pool);
}

IDirect3DVolumeTexture8 *Create_Volume_Texture(std::uint32_t width, std::uint32_t height, std::uint32_t depth,
	std::uint32_t levels, DWORD usage, D3DFORMAT format, D3DPOOL pool)
{
	return new NativeVolumeTexture(width, height, depth, levels, usage, format, pool);
}

IDirect3DSurface8 *Create_Surface(std::uint32_t width, std::uint32_t height, D3DFORMAT format)
{
	auto *level = new SurfaceLevel();
	level->Allocate(format, width, height, 1u);
	return new NativeSurface(nullptr, GUID{}, level, format, 0, D3DPOOL_SYSTEMMEM, true);
}

IDirect3DVertexBuffer8 *Create_Vertex_Buffer(std::uint32_t length, DWORD usage, DWORD fvf, D3DPOOL pool)
{
	return new NativeVertexBuffer(length, usage, fvf, pool);
}

IDirect3DIndexBuffer8 *Create_Index_Buffer(std::uint32_t length, DWORD usage, D3DFORMAT format, D3DPOOL pool)
{
	return new NativeIndexBuffer(length, usage, format, pool);
}

HRESULT Copy_Texture(IDirect3DBaseTexture8 *source, IDirect3DBaseTexture8 *destination)
{
	if (source == nullptr || destination == nullptr || source->GetType() != destination->GetType())
		return D3DERR_INVALIDCALL;
	const std::uint32_t levels = std::min(source->GetLevelCount(), destination->GetLevelCount());
	switch (source->GetType())
	{
	case D3DRTYPE_TEXTURE:
	{
		auto *src = static_cast<IDirect3DTexture8 *>(source);
		auto *dst = static_cast<IDirect3DTexture8 *>(destination);
		for (std::uint32_t level = 0u; level < levels; ++level)
		{
			D3DSURFACE_DESC desc{};
			if (FAILED(dst->GetLevelDesc(level, &desc)))
				return D3DERR_INVALIDCALL;
			D3DLOCKED_RECT srcRect{};
			D3DLOCKED_RECT dstRect{};
			if (FAILED(src->LockRect(level, &srcRect, nullptr, D3DLOCK_READONLY)))
				return D3DERR_INVALIDCALL;
			if (FAILED(dst->LockRect(level, &dstRect, nullptr, 0)))
			{
				src->UnlockRect(level);
				return D3DERR_INVALIDCALL;
			}
			Copy_Surface_Rows(srcRect.pBits, static_cast<std::uint32_t>(srcRect.Pitch), dstRect.pBits,
				static_cast<std::uint32_t>(dstRect.Pitch), desc.Format, desc.Width, desc.Height);
			dst->UnlockRect(level);
			src->UnlockRect(level);
		}
		return D3D_OK;
	}
	case D3DRTYPE_CUBETEXTURE:
	{
		auto *src = static_cast<IDirect3DCubeTexture8 *>(source);
		auto *dst = static_cast<IDirect3DCubeTexture8 *>(destination);
		for (std::uint32_t face = 0u; face < 6u; ++face)
		{
			const auto cubeFace = static_cast<D3DCUBEMAP_FACES>(face);
			for (std::uint32_t level = 0u; level < levels; ++level)
			{
				D3DSURFACE_DESC desc{};
				if (FAILED(dst->GetLevelDesc(level, &desc)))
					return D3DERR_INVALIDCALL;
				D3DLOCKED_RECT srcRect{};
				D3DLOCKED_RECT dstRect{};
				if (FAILED(src->LockRect(cubeFace, level, &srcRect, nullptr, D3DLOCK_READONLY)))
					return D3DERR_INVALIDCALL;
				if (FAILED(dst->LockRect(cubeFace, level, &dstRect, nullptr, 0)))
				{
					src->UnlockRect(cubeFace, level);
					return D3DERR_INVALIDCALL;
				}
				Copy_Surface_Rows(srcRect.pBits, static_cast<std::uint32_t>(srcRect.Pitch), dstRect.pBits,
					static_cast<std::uint32_t>(dstRect.Pitch), desc.Format, desc.Width, desc.Height);
				dst->UnlockRect(cubeFace, level);
				src->UnlockRect(cubeFace, level);
			}
		}
		return D3D_OK;
	}
	case D3DRTYPE_VOLUMETEXTURE:
	{
		auto *src = static_cast<IDirect3DVolumeTexture8 *>(source);
		auto *dst = static_cast<IDirect3DVolumeTexture8 *>(destination);
		for (std::uint32_t level = 0u; level < levels; ++level)
		{
			D3DVOLUME_DESC desc{};
			if (FAILED(dst->GetLevelDesc(level, &desc)))
				return D3DERR_INVALIDCALL;
			D3DLOCKED_BOX srcBox{};
			D3DLOCKED_BOX dstBox{};
			if (FAILED(src->LockBox(level, &srcBox, nullptr, D3DLOCK_READONLY)))
				return D3DERR_INVALIDCALL;
			if (FAILED(dst->LockBox(level, &dstBox, nullptr, 0)))
			{
				src->UnlockBox(level);
				return D3DERR_INVALIDCALL;
			}
			for (std::uint32_t z = 0u; z < desc.Depth; ++z)
			{
				const auto *srcSlice =
					static_cast<const std::uint8_t *>(srcBox.pBits) + static_cast<std::size_t>(z) * srcBox.SlicePitch;
				auto *dstSlice =
					static_cast<std::uint8_t *>(dstBox.pBits) + static_cast<std::size_t>(z) * dstBox.SlicePitch;
				Copy_Surface_Rows(srcSlice, static_cast<std::uint32_t>(srcBox.RowPitch), dstSlice,
					static_cast<std::uint32_t>(dstBox.RowPitch), desc.Format, desc.Width, desc.Height);
			}
			dst->UnlockBox(level);
			src->UnlockBox(level);
		}
		return D3D_OK;
	}
	default:
		return D3DERR_INVALIDCALL;
	}
}

}
