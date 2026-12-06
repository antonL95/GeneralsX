#include "NativeResources.h"

#include <algorithm>
#include <atomic>
#include <cstring>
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
		if (Container != nullptr)
			Container->AddRef();
	}

	~NativeSurface()
	{
		if (Owned)
			delete Level;
		if (Container != nullptr)
			Container->Release();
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
		for (std::uint32_t i = 0u; i < count; ++i)
			Levels[i].Allocate(format, std::max(1u, width >> i), std::max(1u, height >> i), 1u);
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
		if (Level >= Levels.size() || ppSurfaceLevel == nullptr)
			return D3DERR_INVALIDCALL;
		*ppSurfaceLevel = new NativeSurface(this, GuidTexture8, &Levels[Level], Format, Usage, Pool, false);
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
	PrivateDataStore PrivateData;
};

class NativeCubeTexture final : public IDirect3DCubeTexture8
{
public:
	NativeCubeTexture(std::uint32_t edgeLength, std::uint32_t levelCount, DWORD usage, D3DFORMAT format, D3DPOOL pool)
		: Format(format), Usage(usage), Pool(pool), LevelCount(Compute_Level_Count(edgeLength, edgeLength, 1u, levelCount))
	{
		Faces.resize(static_cast<std::size_t>(LevelCount) * 6u);
		for (std::uint32_t face = 0u; face < 6u; ++face)
			for (std::uint32_t i = 0u; i < LevelCount; ++i)
			{
				const std::uint32_t edge = std::max(1u, edgeLength >> i);
				Faces[face * LevelCount + i].Allocate(format, edge, edge, 1u);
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
		*ppCubeMapSurface =
			new NativeSurface(this, GuidCubeTexture8, &Faces[face * LevelCount + Level], Format, Usage, Pool, false);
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
