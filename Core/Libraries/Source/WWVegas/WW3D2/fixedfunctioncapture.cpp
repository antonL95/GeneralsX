#include "RetailShader/Bytecode.h"
#include "RetailShader/FixedDraw.h"
#include "RetailShader/FixedFunction.h"
#include "RetailShader/Translator.h"

#include "fixedfunctioncapture.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace FixedFunctionCapture
{
namespace
{

unsigned SeenDraws = 0;
unsigned Frame = 0;
bool FrameKnown = false;
unsigned Written = 0;
std::set<uint64_t> CapturedKeys;

struct Census_Entry
{
	uint64_t Vertex = 0;
	uint64_t Pixel = 0;
	bool PixelShader = false;
	unsigned Draws = 0;
	unsigned First_Frame = 0;
	std::string Result;
};

std::map<std::pair<uint64_t, uint64_t>, Census_Entry> Census;
unsigned Census_Written_Frame = 0;

unsigned Environment_Number(const char *name, unsigned fallback)
{
	const char *value = std::getenv(name);
	return value ? static_cast<unsigned>(std::strtoul(value, nullptr, 10)) : fallback;
}

class Writer
{
public:
	explicit Writer(const char *path) : File(std::fopen(path, "wb")) {}
	~Writer()
	{
		if (File)
			std::fclose(File);
	}
	Writer(const Writer &) = delete;
	Writer &operator=(const Writer &) = delete;

	bool Ok() const { return File && Good; }
	void Bytes(const void *data, size_t size)
	{
		if (File && size)
			Good = std::fwrite(data, 1, size, File) == size && Good;
	}
	void Word(uint32_t value) { Bytes(&value, sizeof(value)); }
	void Floats(const float *values, size_t count) { Bytes(values, count * sizeof(float)); }

private:
	std::FILE *File;
	bool Good = true;
};

struct Draw_Data
{
	uint32_t Fvf = 0;
	uint32_t Stride = 0;
	std::vector<uint8_t> Vertices;
	std::vector<uint32_t> Indices;
	std::vector<uint32_t> PixelShader;
	float PixelConstants[capturedPixelConstants][4] = {};
	RetailShader::FixedDrawState State;
	std::vector<uint32_t> LightIndices;
	D3DVIEWPORT8 Viewport{};
	IDirect3DBaseTexture8 *Textures[capturedStages] = {};
};

uint32_t Index_Count(D3DPRIMITIVETYPE type, unsigned primitiveCount)
{
	switch (type)
	{
		case D3DPT_POINTLIST: return primitiveCount;
		case D3DPT_LINELIST: return primitiveCount * 2;
		case D3DPT_LINESTRIP: return primitiveCount + 1;
		case D3DPT_TRIANGLELIST: return primitiveCount * 3;
		case D3DPT_TRIANGLESTRIP:
		case D3DPT_TRIANGLEFAN: return primitiveCount + 2;
		default: return 0;
	}
}

void Copy_Matrix(const D3DMATRIX &in, float (&out)[4][4])
{
	for (unsigned row = 0; row < 4; ++row)
		for (unsigned column = 0; column < 4; ++column)
			out[row][column] = in.m[row][column];
}

void Copy_Color(const D3DCOLORVALUE &in, float (&out)[4])
{
	out[0] = in.r;
	out[1] = in.g;
	out[2] = in.b;
	out[3] = in.a;
}

RetailShader::TextureKind Texture_Kind(IDirect3DBaseTexture8 *texture)
{
	if (!texture)
		return RetailShader::TextureKind::Texture2D;
	switch (texture->GetType())
	{
		case D3DRTYPE_CUBETEXTURE: return RetailShader::TextureKind::Cube;
		case D3DRTYPE_VOLUMETEXTURE: return RetailShader::TextureKind::Volume;
		default: return RetailShader::TextureKind::Texture2D;
	}
}

bool Read_Geometry(IDirect3DDevice8 *device, D3DPRIMITIVETYPE type, unsigned minIndex, unsigned vertexCount,
	unsigned startIndex, unsigned primitiveCount, Draw_Data &data)
{
	IDirect3DVertexBuffer8 *vertexBuffer = nullptr;
	UINT stride = 0;
	IDirect3DIndexBuffer8 *indexBuffer = nullptr;
	UINT baseVertex = 0;
	device->GetStreamSource(0, &vertexBuffer, &stride);
	device->GetIndices(&indexBuffer, &baseVertex);
	bool ok = vertexBuffer && indexBuffer && stride == data.Stride;
	const uint32_t indexCount = Index_Count(type, primitiveCount);
	if (ok)
	{
		D3DINDEXBUFFER_DESC desc{};
		BYTE *bytes = nullptr;
		const uint32_t indexSize = SUCCEEDED(indexBuffer->GetDesc(&desc)) && desc.Format == D3DFMT_INDEX32 ? 4u : 2u;
		ok = indexCount && SUCCEEDED(indexBuffer->Lock(startIndex * indexSize, indexCount * indexSize, &bytes, D3DLOCK_READONLY));
		if (ok)
		{
			for (uint32_t i = 0; i < indexCount; ++i)
			{
				uint32_t value = 0;
				std::memcpy(&value, bytes + i * indexSize, indexSize);
				ok = ok && value >= minIndex && value < minIndex + vertexCount;
				data.Indices.push_back(value - minIndex);
			}
			indexBuffer->Unlock();
		}
	}
	if (ok)
	{
		BYTE *bytes = nullptr;
		ok = SUCCEEDED(vertexBuffer->Lock((baseVertex + minIndex) * stride, vertexCount * stride, &bytes, D3DLOCK_READONLY));
		if (ok)
		{
			data.Vertices.assign(bytes, bytes + static_cast<size_t>(vertexCount) * stride);
			vertexBuffer->Unlock();
		}
	}
	if (vertexBuffer)
		vertexBuffer->Release();
	if (indexBuffer)
		indexBuffer->Release();
	return ok;
}

void Read_State(IDirect3DDevice8 *device, D3DPRIMITIVETYPE type, Draw_Data &data)
{
	auto &state = data.State;
	for (uint32_t index = 0; index < capturedRenderStates; ++index)
	{
		DWORD value = 0;
		if (SUCCEEDED(device->GetRenderState(static_cast<D3DRENDERSTATETYPE>(index), &value)))
			state.render[index] = value;
	}
	for (uint32_t stage = 0; stage < capturedStages; ++stage)
	{
		for (uint32_t index = 1; index < capturedStageStates; ++index)
		{
			DWORD value = 0;
			if (SUCCEEDED(device->GetTextureStageState(stage, static_cast<D3DTEXTURESTAGESTATETYPE>(index), &value)))
				state.stage[stage][index] = value;
		}
		IDirect3DBaseTexture8 *texture = nullptr;
		device->GetTexture(stage, &texture);
		data.Textures[stage] = texture;
		state.textures[stage] = Texture_Kind(texture);
	}
	D3DMATRIX matrix;
	if (SUCCEEDED(device->GetTransform(D3DTS_WORLD, &matrix)))
		Copy_Matrix(matrix, state.world);
	if (SUCCEEDED(device->GetTransform(D3DTS_VIEW, &matrix)))
		Copy_Matrix(matrix, state.view);
	if (SUCCEEDED(device->GetTransform(D3DTS_PROJECTION, &matrix)))
		Copy_Matrix(matrix, state.projection);
	for (uint32_t stage = 0; stage < capturedStages; ++stage)
		if (SUCCEEDED(device->GetTransform(static_cast<D3DTRANSFORMSTATETYPE>(D3DTS_TEXTURE0 + stage), &matrix)))
			Copy_Matrix(matrix, state.texture[stage]);
	D3DMATERIAL8 material{};
	if (SUCCEEDED(device->GetMaterial(&material)))
	{
		Copy_Color(material.Diffuse, state.material[0]);
		Copy_Color(material.Ambient, state.material[1]);
		Copy_Color(material.Specular, state.material[2]);
		Copy_Color(material.Emissive, state.material[3]);
		state.materialPower = material.Power;
	}
	for (uint32_t index = 0; index < capturedLights; ++index)
	{
		BOOL enabled = FALSE;
		D3DLIGHT8 light{};
		if (FAILED(device->GetLightEnable(index, &enabled)) || !enabled || FAILED(device->GetLight(index, &light)))
			continue;
		RetailShader::FixedLightState out;
		out.type = light.Type;
		Copy_Color(light.Diffuse, out.diffuse);
		Copy_Color(light.Specular, out.specular);
		Copy_Color(light.Ambient, out.ambient);
		out.position[0] = light.Position.x;
		out.position[1] = light.Position.y;
		out.position[2] = light.Position.z;
		out.direction[0] = light.Direction.x;
		out.direction[1] = light.Direction.y;
		out.direction[2] = light.Direction.z;
		out.range = light.Range;
		out.falloff = light.Falloff;
		out.attenuation[0] = light.Attenuation0;
		out.attenuation[1] = light.Attenuation1;
		out.attenuation[2] = light.Attenuation2;
		out.theta = light.Theta;
		out.phi = light.Phi;
		state.lights.push_back(out);
		data.LightIndices.push_back(index);
	}
	device->GetViewport(&data.Viewport);
	state.viewport[0] = float(data.Viewport.X);
	state.viewport[1] = float(data.Viewport.Y);
	state.viewport[2] = float(data.Viewport.Width);
	state.viewport[3] = float(data.Viewport.Height);
	state.points = type == D3DPT_POINTLIST;
}

void Read_Pixel_Shader(IDirect3DDevice8 *device, Draw_Data &data)
{
	DWORD handle = 0;
	DWORD size = 0;
	if (FAILED(device->GetPixelShader(&handle)) || !handle || FAILED(device->GetPixelShaderFunction(handle, nullptr, &size)) || !size)
		return;
	data.PixelShader.resize((size + 3) / 4);
	if (FAILED(device->GetPixelShaderFunction(handle, data.PixelShader.data(), &size)))
		data.PixelShader.clear();
	else
		device->GetPixelShaderConstant(0, data.PixelConstants, capturedPixelConstants);
}

void Write_Texture(Writer &out, IDirect3DBaseTexture8 *base)
{
	D3DSURFACE_DESC desc{};
	D3DLOCKED_RECT locked{};
	auto *texture = base && base->GetType() == D3DRTYPE_TEXTURE ? static_cast<IDirect3DTexture8 *>(base) : nullptr;
	if (!texture || FAILED(texture->GetLevelDesc(0, &desc)) || FAILED(texture->LockRect(0, &locked, nullptr, D3DLOCK_READONLY)))
	{
		out.Word(0);
		return;
	}
	const bool block = desc.Format == D3DFMT_DXT1 || desc.Format == D3DFMT_DXT2 || desc.Format == D3DFMT_DXT3 ||
		desc.Format == D3DFMT_DXT4 || desc.Format == D3DFMT_DXT5;
	const uint32_t blockBytes = desc.Format == D3DFMT_DXT1 ? 8u : 16u;
	uint32_t rowBytes = 0;
	uint32_t rows = 0;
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
		out.Word(0);
		return;
	}
	out.Word(desc.Format);
	out.Word(desc.Width);
	out.Word(desc.Height);
	out.Word(rowBytes);
	out.Word(rows);
	for (uint32_t row = 0; row < rows; ++row)
		out.Bytes(static_cast<const uint8_t *>(locked.pBits) + static_cast<size_t>(row) * locked.Pitch, rowBytes);
	texture->UnlockRect(0);
}

void Write_Capture(const std::string &path, const std::string &label, D3DPRIMITIVETYPE type, const Draw_Data &data)
{
	Writer out(path.c_str());
	const auto &state = data.State;
	out.Word(captureMagic);
	out.Word(captureVersion);
	out.Word(static_cast<uint32_t>(label.size()));
	out.Bytes(label.data(), label.size());
	out.Word(type);
	out.Word(data.Fvf);
	out.Word(data.Stride);
	out.Word(static_cast<uint32_t>(data.Vertices.size() / data.Stride));
	out.Bytes(data.Vertices.data(), data.Vertices.size());
	out.Word(static_cast<uint32_t>(data.Indices.size()));
	out.Bytes(data.Indices.data(), data.Indices.size() * sizeof(uint32_t));
	out.Bytes(state.render.data(), sizeof(state.render));
	for (const auto &stage : state.stage)
		out.Bytes(stage.data(), sizeof(stage));
	out.Floats(&state.world[0][0], 16);
	out.Floats(&state.view[0][0], 16);
	out.Floats(&state.projection[0][0], 16);
	for (const auto &matrix : state.texture)
		out.Floats(&matrix[0][0], 16);
	out.Floats(&state.material[0][0], 16);
	out.Floats(&state.materialPower, 1);
	out.Word(static_cast<uint32_t>(state.lights.size()));
	for (size_t index = 0; index < state.lights.size(); ++index)
	{
		const auto &light = state.lights[index];
		out.Word(data.LightIndices[index]);
		out.Word(light.type);
		out.Floats(light.diffuse, 4);
		out.Floats(light.specular, 4);
		out.Floats(light.ambient, 4);
		out.Floats(light.position, 3);
		out.Floats(light.direction, 3);
		out.Floats(&light.range, 1);
		out.Floats(&light.falloff, 1);
		out.Floats(light.attenuation, 3);
		out.Floats(&light.theta, 1);
		out.Floats(&light.phi, 1);
	}
	out.Word(data.Viewport.X);
	out.Word(data.Viewport.Y);
	out.Word(data.Viewport.Width);
	out.Word(data.Viewport.Height);
	out.Floats(&data.Viewport.MinZ, 1);
	out.Floats(&data.Viewport.MaxZ, 1);
	out.Word(static_cast<uint32_t>(data.PixelShader.size()));
	out.Bytes(data.PixelShader.data(), data.PixelShader.size() * sizeof(uint32_t));
	if (!data.PixelShader.empty())
		out.Floats(&data.PixelConstants[0][0], capturedPixelConstants * 4);
	for (uint32_t stage = 0; stage < capturedStages; ++stage)
	{
		out.Word(static_cast<uint32_t>(state.textures[stage]));
		Write_Texture(out, data.Textures[stage]);
	}
	std::fprintf(stderr, "[FixedFunctionCapture] %s: %zu vertices, %zu indices, %s: %s\n", label.c_str(),
		data.Vertices.size() / data.Stride, data.Indices.size(), path.c_str(), out.Ok() ? "ok" : "failed");
}


const char *Census_Path()
{
	static const char *path = std::getenv("GENERALSX_FIXED_KEY_CENSUS");
	return path;
}

void Write_Census()
{
	FILE *file = std::fopen(Census_Path(), "w");
	if (!file)
		return;
	unsigned refused = 0;
	for (const auto &[key, entry] : Census)
	{
		refused += entry.Result != "ok";
		std::fprintf(file, "key\t%016llx\t%s\t%016llx\tdraws=%u\tfirst-frame=%u\t%s\n",
			static_cast<unsigned long long>(entry.Vertex), entry.PixelShader ? "ps" : "ff-ps",
			static_cast<unsigned long long>(entry.Pixel), entry.Draws, entry.First_Frame, entry.Result.c_str());
	}
	std::fprintf(file, "census\tkeys=%zu\trefused=%u\tlast-frame=%u\n", Census.size(), refused, Frame);
	std::fclose(file);
}

std::string Own_Writer_Result(const RetailShader::FixedVertexKey &vertexKey, const RetailShader::FixedPixelKey *pixelKey,
	const std::vector<uint32_t> &pixelShader)
{
	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	std::string error;
	if (!RetailShader::fixedVertexShader(vertexKey, error, options))
		return "refused vertex: " + error;
	if (vertexKey.position != RetailShader::PositionKind::Screen && !vertexKey.clipPlanes)
	{
		RetailShader::FixedVertexKey clipKey = vertexKey;
		clipKey.clipPlanes = true;
		if (!RetailShader::fixedVertexShader(clipKey, error, options))
			return "refused vertex clip: " + error;
	}
	if (pixelKey && !RetailShader::fixedPixelShader(*pixelKey, error, options))
		return "refused pixel: " + error;
	if (!pixelKey && !RetailShader::translate(pixelShader, options, error))
		return "refused pixel shader: " + error;
	return "ok";
}

void Census_Draw(IDirect3DDevice8 *device, D3DPRIMITIVETYPE type)
{
	DWORD vertexShader = 0;
	if (FAILED(device->GetVertexShader(&vertexShader)) || (vertexShader & 1u))
		return;
	Draw_Data data;
	data.Fvf = vertexShader;
	std::string error;
	const auto elements = RetailShader::fvfElements(data.Fvf, data.Stride, error);
	if (!elements)
		return;
	data.State.elements = *elements;
	Read_State(device, type, data);
	Read_Pixel_Shader(device, data);
	for (auto *texture : data.Textures)
		if (texture)
			texture->Release();
	const bool pixelFixed = data.PixelShader.empty();
	const auto vertexKey = RetailShader::fixedVertexKey(data.State, pixelFixed, error);
	const auto pixelKey = pixelFixed ? RetailShader::fixedPixelKey(data.State, error) : std::optional<RetailShader::FixedPixelKey>{};
	if (!vertexKey || (pixelFixed && !pixelKey))
		return;
	const uint64_t vertexHash = RetailShader::fixedKeyHash(*vertexKey);
	const uint64_t pixelHash = pixelKey ? RetailShader::fixedKeyHash(*pixelKey) : RetailShader::bytecodeHash(data.PixelShader);
	auto [entry, added] = Census.try_emplace(std::make_pair(vertexHash, pixelHash));
	++entry->second.Draws;
	if (!added)
		return;
	entry->second.Vertex = vertexHash;
	entry->second.Pixel = pixelHash;
	entry->second.PixelShader = !pixelFixed;
	entry->second.First_Frame = Frame;
	entry->second.Result = Own_Writer_Result(*vertexKey, pixelKey ? &*pixelKey : nullptr, data.PixelShader);
	Write_Census();
}

}

bool Enabled()
{
	static const bool enabled = std::getenv("GENERALSX_CAPTURE_FF_DRAW") != nullptr || Census_Path() != nullptr;
	return enabled;
}

bool Frame_Wanted()
{
	unsigned first = 0;
	unsigned last = ~0u;
	if (const char *frames = std::getenv("GENERALSX_CAPTURE_FF_DRAW_FRAMES"))
	{
		if (std::sscanf(frames, "%u-%u", &first, &last) != 2)
			first = last = static_cast<unsigned>(std::strtoul(frames, nullptr, 10));
		if (!FrameKnown)
			return false;
	}
	return Frame >= first && Frame <= last;
}

void Set_Frame(unsigned frame)
{
	Frame = frame;
	FrameKnown = true;
	if (Census_Path() && !Census.empty() && frame >= Census_Written_Frame + 30)
	{
		Census_Written_Frame = frame;
		Write_Census();
	}
}

static void Capture_Draw(IDirect3DDevice8 *device, D3DPRIMITIVETYPE type, const std::function<bool(Draw_Data &)> &readGeometry)
{
	if (Census_Path())
		Census_Draw(device, type);
	if (!std::getenv("GENERALSX_CAPTURE_FF_DRAW"))
		return;
	if (Written >= Environment_Number("GENERALSX_CAPTURE_FF_DRAW_COUNT", 1) || !Frame_Wanted())
		return;
	DWORD vertexShader = 0;
	if (FAILED(device->GetVertexShader(&vertexShader)) || (vertexShader & 1u))
		return;
	if (SeenDraws++ < Environment_Number("GENERALSX_CAPTURE_FF_DRAW_INDEX", 0))
		return;
	Draw_Data data;
	data.Fvf = vertexShader;
	std::string error;
	const auto elements = RetailShader::fvfElements(data.Fvf, data.Stride, error);
	if (!elements)
	{
		std::fprintf(stderr, "[FixedFunctionCapture] skipped draw: %s\n", error.c_str());
		return;
	}
	data.State.elements = *elements;
	Read_State(device, type, data);
	Read_Pixel_Shader(device, data);
	const auto release = [&data]() {
		for (auto *texture : data.Textures)
			if (texture)
				texture->Release();
	};
	const bool pixelFixed = data.PixelShader.empty();
	const auto vertexKey = RetailShader::fixedVertexKey(data.State, pixelFixed, error);
	const auto pixelKey = pixelFixed ? RetailShader::fixedPixelKey(data.State, error) : std::optional<RetailShader::FixedPixelKey>{};
	if (!vertexKey || (pixelFixed && !pixelKey))
	{
		std::fprintf(stderr, "[FixedFunctionCapture] skipped draw: %s\n", error.c_str());
		release();
		return;
	}
	uint64_t key = RetailShader::fixedKeyHash(*vertexKey);
	key = key * 31 + (pixelKey ? RetailShader::fixedKeyHash(*pixelKey) : data.PixelShader.size());
	if (std::getenv("GENERALSX_CAPTURE_FF_DRAW_DISTINCT") && !CapturedKeys.insert(key).second)
	{
		release();
		return;
	}
	if (!readGeometry(data))
	{
		std::fprintf(stderr, "[FixedFunctionCapture] skipped draw: geometry not readable\n");
		CapturedKeys.erase(key);
		release();
		return;
	}
	char label[96];
	std::snprintf(label, sizeof(label), "frame%u-draw%u-key%016llx", Frame, SeenDraws - 1, static_cast<unsigned long long>(key));
	const std::string path = std::string(std::getenv("GENERALSX_CAPTURE_FF_DRAW")) + "." + std::to_string(Written++);
	Write_Capture(path, label, type, data);
	release();
}

void Capture_Indexed_Draw(IDirect3DDevice8 *device, D3DPRIMITIVETYPE type, unsigned minIndex, unsigned vertexCount,
	unsigned startIndex, unsigned primitiveCount)
{
	Capture_Draw(device, type, [&](Draw_Data &data) {
		return Read_Geometry(device, type, minIndex, vertexCount, startIndex, primitiveCount, data);
	});
}

void Capture_Up_Draw(IDirect3DDevice8 *device, D3DPRIMITIVETYPE type, unsigned primitiveCount, const void *vertices,
	unsigned stride, unsigned vertexCount, const void *indices, D3DFORMAT indexFormat)
{
	Capture_Draw(device, type, [&](Draw_Data &data) {
		const uint32_t indexCount = Index_Count(type, primitiveCount);
		if (!vertices || stride != data.Stride || !indexCount)
			return false;
		if (!indices)
			vertexCount = indexCount;
		const uint32_t indexSize = indexFormat == D3DFMT_INDEX32 ? 4u : 2u;
		for (uint32_t i = 0; i < indexCount; ++i)
		{
			uint32_t value = i;
			if (indices)
				std::memcpy(&value, static_cast<const uint8_t *>(indices) + i * indexSize, indexSize);
			if (value >= vertexCount)
				return false;
			data.Indices.push_back(value);
		}
		const auto *bytes = static_cast<const uint8_t *>(vertices);
		data.Vertices.assign(bytes, bytes + static_cast<size_t>(vertexCount) * stride);
		return true;
	});
}

}
