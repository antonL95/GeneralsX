#include "W3DDevice/GameClient/RetailEffectCapture.h"

#if defined(__linux__) || defined(__APPLE__)
#include <d3d9.h>
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <map>
#include <string>

namespace RetailFX
{

#if defined(__linux__) || defined(__APPLE__)
namespace
{

unsigned seenDraws = 0;
unsigned written = 0;
std::map<std::string, unsigned, std::less<>> capturedLabels;

unsigned environmentNumber(const char *name, unsigned fallback)
{
	const char *value = std::getenv(name);
	return value ? static_cast<unsigned>(std::strtoul(value, nullptr, 10)) : fallback;
}

class Writer
{
public:
	explicit Writer(const char *path) : m_file(std::fopen(path, "wb")) {}
	~Writer()
	{
		if (m_file)
			std::fclose(m_file);
	}
	Writer(const Writer &) = delete;
	Writer &operator=(const Writer &) = delete;

	bool ok() const { return m_file && m_ok; }
	void bytes(const void *data, size_t size)
	{
		if (m_file && size)
			m_ok = std::fwrite(data, 1, size, m_file) == size && m_ok;
	}
	void word(uint32_t value) { bytes(&value, sizeof(value)); }

private:
	std::FILE *m_file;
	bool m_ok = true;
};

template<class T>
struct Release
{
	void operator()(T *value) const { value->Release(); }
};

template<class T>
using Com = std::unique_ptr<T, Release<T>>;

bool rowLayout(D3DFORMAT format, uint32_t width, uint32_t height, uint32_t &rowBytes, uint32_t &rows)
{
	const bool block = format == D3DFMT_DXT1 || format == D3DFMT_DXT2 || format == D3DFMT_DXT3 ||
		format == D3DFMT_DXT4 || format == D3DFMT_DXT5;
	if (block)
	{
		rowBytes = (width + 3) / 4 * (format == D3DFMT_DXT1 ? 8u : 16u);
		rows = (height + 3) / 4;
	}
	else if (format == D3DFMT_A8R8G8B8 || format == D3DFMT_X8R8G8B8)
	{
		rowBytes = width * 4;
		rows = height;
	}
	else if (format == D3DFMT_A4R4G4B4 || format == D3DFMT_R5G6B5 || format == D3DFMT_A1R5G5B5 ||
		format == D3DFMT_X1R5G5B5)
	{
		rowBytes = width * 2;
		rows = height;
	}
	else
		return false;
	return true;
}

void writeHeader(Writer &out, D3DFORMAT format, uint32_t width, uint32_t height, uint32_t depth, uint32_t rowBytes, uint32_t rows)
{
	out.word(format);
	out.word(width);
	out.word(height);
	out.word(depth);
	out.word(rowBytes);
	out.word(rows);
}

void writeRows(Writer &out, const void *bits, size_t pitch, uint32_t rowBytes, uint32_t rows)
{
	for (uint32_t row = 0; row < rows; ++row)
		out.bytes(static_cast<const uint8_t *>(bits) + row * pitch, rowBytes);
}

bool writeVolume(Writer &out, IDirect3DVolumeTexture9 *volume)
{
	D3DVOLUME_DESC desc{};
	uint32_t rowBytes = 0, rows = 0;
	D3DLOCKED_BOX box{};
	if (FAILED(volume->GetLevelDesc(0, &desc)) || !rowLayout(desc.Format, desc.Width, desc.Height, rowBytes, rows) ||
		FAILED(volume->LockBox(0, &box, nullptr, D3DLOCK_READONLY)))
		return false;
	if (static_cast<uint32_t>(box.RowPitch) < rowBytes)
	{
		volume->UnlockBox(0);
		return false;
	}
	writeHeader(out, desc.Format, desc.Width, desc.Height, desc.Depth, rowBytes, rows * desc.Depth);
	for (uint32_t slice = 0; slice < desc.Depth; ++slice)
		writeRows(out, static_cast<const uint8_t *>(box.pBits) + static_cast<size_t>(slice) * box.SlicePitch, box.RowPitch,
			rowBytes, rows);
	volume->UnlockBox(0);
	return true;
}

bool writeSurface(Writer &out, IDirect3DDevice9 *device, IDirect3DTexture9 *texture)
{
	D3DSURFACE_DESC desc{};
	uint32_t rowBytes = 0, rows = 0;
	if (FAILED(texture->GetLevelDesc(0, &desc)) || !rowLayout(desc.Format, desc.Width, desc.Height, rowBytes, rows))
		return false;
	D3DLOCKED_RECT locked{};
	if (!(desc.Usage & D3DUSAGE_RENDERTARGET))
	{
		if (FAILED(texture->LockRect(0, &locked, nullptr, D3DLOCK_READONLY)))
			return false;
		const bool fits = static_cast<uint32_t>(locked.Pitch) >= rowBytes;
		if (fits)
		{
			writeHeader(out, desc.Format, desc.Width, desc.Height, 0, rowBytes, rows);
			writeRows(out, locked.pBits, locked.Pitch, rowBytes, rows);
		}
		texture->UnlockRect(0);
		return fits;
	}
	IDirect3DSurface9 *level = nullptr;
	IDirect3DSurface9 *copy = nullptr;
	if (!device || FAILED(texture->GetSurfaceLevel(0, &level)))
		return false;
	const Com<IDirect3DSurface9> source(level);
	if (FAILED(device->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, &copy, nullptr)))
		return false;
	const Com<IDirect3DSurface9> target(copy);
	if (FAILED(device->GetRenderTargetData(source.get(), target.get())) ||
		FAILED(target->LockRect(&locked, nullptr, D3DLOCK_READONLY)))
		return false;
	const bool fits = static_cast<uint32_t>(locked.Pitch) >= rowBytes;
	if (fits)
	{
		writeHeader(out, desc.Format, desc.Width, desc.Height, 0, rowBytes, rows);
		writeRows(out, locked.pBits, locked.Pitch, rowBytes, rows);
	}
	target->UnlockRect();
	return fits;
}

void writeTexture(Writer &out, IDirect3DDevice9 *device, unsigned slot, void *handle)
{
	auto *base = static_cast<IDirect3DBaseTexture9 *>(handle);
	const D3DRESOURCETYPE type = base ? base->GetType() : D3DRTYPE_TEXTURE;
	bool written = false;
	if (base && type == D3DRTYPE_VOLUMETEXTURE)
		written = writeVolume(out, static_cast<IDirect3DVolumeTexture9 *>(base));
	else if (base && type == D3DRTYPE_TEXTURE)
		written = writeSurface(out, device, static_cast<IDirect3DTexture9 *>(base));
	if (!written)
	{
		out.word(0);
		std::fprintf(stderr, "[RetailFX] Capture sampler %u: texture type %d not readable, white used\n", slot,
			base ? static_cast<int>(type) : -1);
	}
}

}

bool captureWanted(const CaptureDraw &draw)
{
	const unsigned perPass = environmentNumber("GENERALSX_CAPTURE_RETAIL_DRAW_PER_PASS", 0);
	const std::string_view key = perPass && !draw.pass.empty() ? draw.pass : draw.label;
	const auto known = capturedLabels.find(key);
	if (!std::getenv("GENERALSX_CAPTURE_RETAIL_DRAW") ||
		written >= environmentNumber("GENERALSX_CAPTURE_RETAIL_DRAW_COUNT", 1) ||
		(known != capturedLabels.end() && known->second >= std::max(perPass, 1u)))
		return false;
	if (const char *filter = std::getenv("GENERALSX_CAPTURE_RETAIL_DRAW_MESH");
		filter && draw.label.find(filter) == std::string_view::npos && draw.pass.find(filter) == std::string_view::npos)
		return false;
	if (draw.indices.size() / 3 < environmentNumber("GENERALSX_CAPTURE_RETAIL_DRAW_MIN_TRIANGLES", 1))
		return false;
	return seenDraws++ >= environmentNumber("GENERALSX_CAPTURE_RETAIL_DRAW_INDEX", 0);
}

void writeCapture(void *handle, void *declaration, const CaptureDraw &draw, const Program &vs, const Program &ps,
	const Registers &vertexRegs, const Registers &pixelRegs, std::span<const CaptureSampler> samplers)
{
	D3DVERTEXELEMENT9 elements[MAXD3DDECLLENGTH + 1]{};
	UINT elementCount = 0;
	if (!declaration || FAILED(static_cast<IDirect3DVertexDeclaration9 *>(declaration)->GetDeclaration(elements, &elementCount)))
		elementCount = 0;
	if (elementCount)
		--elementCount;
	++capturedLabels[std::string(environmentNumber("GENERALSX_CAPTURE_RETAIL_DRAW_PER_PASS", 0) && !draw.pass.empty() ? draw.pass : draw.label)];
	const std::string label = draw.pass.empty() || draw.pass == draw.label ? std::string(draw.label) :
		std::string(draw.pass) + " " + std::string(draw.label);
	auto *device = static_cast<IDirect3DDevice9 *>(handle);
	const std::string path = std::string(std::getenv("GENERALSX_CAPTURE_RETAIL_DRAW")) + "." + std::to_string(written++);
	Writer out(path.c_str());
	D3DVIEWPORT9 viewport{};
	device->GetViewport(&viewport);
	out.word(captureMagic);
	out.word(captureVersion);
	for (const auto *program : {&vs, &ps})
	{
		out.word(static_cast<uint32_t>(program->tokens.size()));
		out.bytes(program->tokens.data(), program->tokens.size() * sizeof(uint32_t));
	}
	out.bytes(vertexRegs.floats.data(), sizeof(vertexRegs.floats));
	for (const int value : vertexRegs.booleans)
		out.word(static_cast<uint32_t>(value));
	out.bytes(pixelRegs.floats.data(), sizeof(pixelRegs.floats));
	out.word(viewport.Width);
	out.word(viewport.Height);
	out.word(draw.alphaTest);
	out.word(draw.alphaRef);
	out.word(draw.alphaBlend);
	out.word(draw.srcBlend);
	out.word(draw.dstBlend);
	out.word(draw.twoSided);
	out.word(elementCount);
	for (UINT i = 0; i < elementCount; ++i)
	{
		out.word(elements[i].Stream);
		out.word(elements[i].Offset);
		out.word(elements[i].Type);
		out.word(elements[i].Usage);
		out.word(elements[i].UsageIndex);
	}
	out.word(draw.stride);
	out.word(static_cast<uint32_t>(draw.vertices.size() / draw.stride));
	out.bytes(draw.vertices.data(), draw.vertices.size());
	out.word(static_cast<uint32_t>(draw.indices.size()));
	out.bytes(draw.indices.data(), draw.indices.size() * sizeof(uint32_t));
	out.word(static_cast<uint32_t>(samplers.size()));
	for (const auto &sampler : samplers)
	{
		out.word(sampler.slot);
		out.word(static_cast<uint32_t>(sampler.states.size()));
		for (const auto &[state, value] : sampler.states)
		{
			out.word(state);
			out.word(value);
		}
		writeTexture(out, device, sampler.slot, sampler.texture);
	}
	out.word(static_cast<uint32_t>(label.size()));
	out.bytes(label.data(), label.size());
	std::fprintf(stderr, "[RetailFX] Captured draw %s (%zu triangles) to %s: %s\n",
		label.c_str(), draw.indices.size() / 3, path.c_str(), out.ok() ? "ok" : "failed");
}

void dumpShadowSurfaceR32F(void *deviceHandle, void *textureHandle, const char *path)
{
	auto *device = static_cast<IDirect3DDevice9 *>(deviceHandle);
	auto *texture = static_cast<IDirect3DTexture9 *>(textureHandle);
	if (!device || !texture || !path || !*path)
		return;
	IDirect3DSurface9 *level = nullptr;
	if (FAILED(texture->GetSurfaceLevel(0, &level)))
		return;
	const Com<IDirect3DSurface9> source(level);
	D3DSURFACE_DESC desc{};
	IDirect3DSurface9 *copy = nullptr;
	if (FAILED(source->GetDesc(&desc)) || desc.Format != D3DFMT_R32F ||
		FAILED(device->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, &copy, nullptr)))
		return;
	const Com<IDirect3DSurface9> target(copy);
	D3DLOCKED_RECT locked{};
	if (FAILED(device->GetRenderTargetData(source.get(), target.get())) ||
		FAILED(target->LockRect(&locked, nullptr, D3DLOCK_READONLY)))
		return;
	const size_t rowBytes = static_cast<size_t>(desc.Width) * sizeof(float);
	if (std::FILE *file = std::fopen(path, "wb"))
	{
		bool wrote = static_cast<size_t>(locked.Pitch) >= rowBytes;
		for (UINT row = 0; wrote && row < desc.Height; ++row)
			wrote = std::fwrite(static_cast<const uint8_t *>(locked.pBits) + static_cast<size_t>(row) * locked.Pitch,
				1, rowBytes, file) == rowBytes;
		wrote = wrote && std::ferror(file) == 0;
		std::fclose(file);
		std::fprintf(stderr, "SHADOW_RT %s %ux%u %s\n", path, desc.Width, desc.Height, wrote ? "written" : "failed");
	}
	target->UnlockRect();
}

#else

bool captureWanted(const CaptureDraw &) { return false; }
void writeCapture(void *, void *, const CaptureDraw &, const Program &, const Program &, const Registers &, const Registers &,
	std::span<const CaptureSampler>) {}
void dumpShadowSurfaceR32F(void *, void *, const char *) {}

#endif

}
