#include "W3DDevice/GameClient/RetailEffectCapture.h"

#if defined(__linux__) || defined(__APPLE__)
#include <d3d9.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>

namespace RetailFX
{

#if defined(__linux__) || defined(__APPLE__)
namespace
{

unsigned seenDraws = 0;
unsigned written = 0;
std::set<std::string, std::less<>> capturedLabels;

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

void writeTexture(Writer &out, void *handle)
{
	auto *base = static_cast<IDirect3DBaseTexture9 *>(handle);
	D3DSURFACE_DESC desc{};
	D3DLOCKED_RECT locked{};
	auto *texture = base && base->GetType() == D3DRTYPE_TEXTURE ? static_cast<IDirect3DTexture9 *>(base) : nullptr;
	if (!texture || FAILED(texture->GetLevelDesc(0, &desc)) || FAILED(texture->LockRect(0, &locked, nullptr, D3DLOCK_READONLY)))
	{
		out.word(0);
		return;
	}
	const bool block = desc.Format == D3DFMT_DXT1 || desc.Format == D3DFMT_DXT2 || desc.Format == D3DFMT_DXT3 ||
		desc.Format == D3DFMT_DXT4 || desc.Format == D3DFMT_DXT5;
	const uint32_t blockBytes = desc.Format == D3DFMT_DXT1 ? 8u : 16u;
	uint32_t rowBytes = 0, rows = 0;
	if (block)
	{
		rowBytes = (desc.Width + 3) / 4 * blockBytes;
		rows = (desc.Height + 3) / 4;
	}
	else if (desc.Format == D3DFMT_A8R8G8B8 || desc.Format == D3DFMT_X8R8G8B8)
	{
		rowBytes = desc.Width * 4;
		rows = desc.Height;
	}
	else if (desc.Format == D3DFMT_A4R4G4B4 || desc.Format == D3DFMT_R5G6B5 || desc.Format == D3DFMT_A1R5G5B5 ||
		desc.Format == D3DFMT_X1R5G5B5)
	{
		rowBytes = desc.Width * 2;
		rows = desc.Height;
	}
	if (!rowBytes || static_cast<uint32_t>(locked.Pitch) < rowBytes)
	{
		texture->UnlockRect(0);
		out.word(0);
		return;
	}
	out.word(desc.Format);
	out.word(desc.Width);
	out.word(desc.Height);
	out.word(rowBytes);
	out.word(rows);
	for (uint32_t row = 0; row < rows; ++row)
		out.bytes(static_cast<const uint8_t *>(locked.pBits) + static_cast<size_t>(row) * locked.Pitch, rowBytes);
	texture->UnlockRect(0);
}

}

bool captureWanted(const CaptureDraw &draw)
{
	const std::string_view key = std::getenv("GENERALSX_CAPTURE_RETAIL_DRAW_PER_PASS") && !draw.pass.empty() ? draw.pass : draw.label;
	if (!std::getenv("GENERALSX_CAPTURE_RETAIL_DRAW") ||
		written >= environmentNumber("GENERALSX_CAPTURE_RETAIL_DRAW_COUNT", 1) ||
		capturedLabels.find(key) != capturedLabels.end())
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
	capturedLabels.emplace(std::getenv("GENERALSX_CAPTURE_RETAIL_DRAW_PER_PASS") && !draw.pass.empty() ? draw.pass : draw.label);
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
		writeTexture(out, sampler.texture);
	}
	out.word(static_cast<uint32_t>(label.size()));
	out.bytes(label.data(), label.size());
	std::fprintf(stderr, "[RetailFX] Captured draw %s (%zu triangles) to %s: %s\n",
		label.c_str(), draw.indices.size() / 3, path.c_str(), out.ok() ? "ok" : "failed");
}

#else

bool captureWanted(const CaptureDraw &) { return false; }
void writeCapture(void *, void *, const CaptureDraw &, const Program &, const Program &, const Registers &, const Registers &,
	std::span<const CaptureSampler>) {}

#endif

}
