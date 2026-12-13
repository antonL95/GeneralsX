#include "W3DDevice/GameClient/W3DLayerTerrainDraw.h"

#include "W3DDevice/GameClient/RetailShadowLayerSpec.h"
#include "W3DDevice/GameClient/W3DLayerRenderCache.h"

#include "WW3D2/FrameMath.h"
#include "WW3D2/RenderEffectLayouts.h"
#include "WW3D2/RenderTextureConvert.h"
#include "WW3D2/RenderTextureDesc.h"
#include "WW3D2/RenderTextureDirtyRect.h"
#include "WW3D2/RetailPass.h"
#include "WW3D2/retailfxstate.h"
#include "RetailShader/EffectState.h"
#include "RetailShader/HandWritten.h"
#include "RetailShader/Translator.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <optional>
#include <vector>

namespace
{
static_assert(sizeof(W3DLayerTerrainVertex) == 40);
static_assert(offsetof(W3DLayerTerrainVertex, position) == 0);
static_assert(offsetof(W3DLayerTerrainVertex, normal) == 12);
static_assert(offsetof(W3DLayerTerrainVertex, diffuse) == 24);
static_assert(offsetof(W3DLayerTerrainVertex, uv) == 28);
static_assert(offsetof(W3DLayerTerrainVertex, fill) == 36);
static_assert(sizeof(W3DLayerVegetationVertex) == 44);
static_assert(offsetof(W3DLayerVegetationVertex, position) == 0);
static_assert(offsetof(W3DLayerVegetationVertex, normal) == 12);
static_assert(offsetof(W3DLayerVegetationVertex, uv) == 24);
static_assert(offsetof(W3DLayerVegetationVertex, sway) == 32);
static_assert(offsetof(W3DLayerVegetationVertex, color) == 40);

constexpr std::uint32_t FvfXyzDUv1 = 0x142u;
constexpr std::uint32_t RenderStateLighting = 137u;
constexpr std::uint32_t RenderStateColorVertex = 141u;
constexpr std::uint32_t RenderStateClipping = 136u;
constexpr std::uint32_t RenderStateDiffuseSource = 145u;
constexpr std::uint32_t StageColorOp = 1u;
constexpr std::uint32_t StageColorArg1 = 2u;
constexpr std::uint32_t StageColorArg2 = 3u;
constexpr std::uint32_t StageAlphaOp = 4u;
constexpr std::uint32_t StageAlphaArg1 = 5u;
constexpr std::uint32_t StageAlphaArg2 = 6u;
constexpr std::uint32_t StageTexcoordIndex = 11u;
constexpr std::uint32_t StageTransformFlags = 24u;
constexpr std::uint32_t TexcoordCameraPosition = 0x00020000u;
constexpr std::uint32_t TransformCount2 = 2u;
constexpr float RetailTerrainNormalizedDepthBias = -0.000001f;

float Retail_Terrain_Depth_Bias(Render::PixelFormat depth)
{
	switch (depth)
	{
	case Render::PixelFormat::Depth16:
		return RetailTerrainNormalizedDepthBias * 0x1p16f;
	case Render::PixelFormat::Depth24Stencil8:
		return RetailTerrainNormalizedDepthBias * 0x1p24f;
	case Render::PixelFormat::Depth32Float:
	case Render::PixelFormat::Depth32FloatStencil8:
		return RetailTerrainNormalizedDepthBias * 0x1p23f;
	default:
		return 0.0f;
	}
}

struct AtlasSampleVertex
{
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	std::uint32_t diffuse = 0xffffffffu;
	float u = 0.0f;
	float v = 0.0f;
};

void Set_Identity(float (&matrix)[4][4])
{
	std::memset(matrix, 0, sizeof(matrix));
	matrix[0][0] = 1.0f;
	matrix[1][1] = 1.0f;
	matrix[2][2] = 1.0f;
	matrix[3][3] = 1.0f;
}

void Multiply_RowMajor(const float (&a)[4][4], const float (&b)[4][4], float (&out)[4][4])
{
	float result[4][4] = {};
	for (unsigned r = 0; r < 4; ++r)
		for (unsigned c = 0; c < 4; ++c)
			result[r][c] = a[r][0] * b[0][c] + a[r][1] * b[1][c] + a[r][2] * b[2][c] + a[r][3] * b[3][c];
	std::memcpy(out, result, sizeof(out));
}

void Make_Translation_RowMajor(float tx, float ty, float tz, float (&out)[4][4])
{
	Set_Identity(out);
	out[3][0] = tx;
	out[3][1] = ty;
	out[3][2] = tz;
}

void Make_Scaling_RowMajor(float sx, float sy, float sz, float (&out)[4][4])
{
	Set_Identity(out);
	out[0][0] = sx;
	out[1][1] = sy;
	out[2][2] = sz;
}

std::string Safe_Error(std::string *out, const std::string &text)
{
	if (out)
		*out = text;
	return text;
}

void Copy_Registers_To_Constants(const RetailFX::Registers &registers, RetailShader::Constants &constants)
{
	for (unsigned i = 0; i < RetailShader::floatConstantCount; ++i)
		std::memcpy(constants.c[i], registers.floats[i].data(), sizeof(constants.c[i]));
	constants.boolMask = 0;
	for (unsigned i = 0; i < RetailShader::boolConstantCount; ++i)
		constants.setBool(i, registers.booleans[i] != 0);
}

bool Build_Effect_Vertex_Layout(const W3DLayerRenderCache &cache, Render::EffectVertexFormat format,
	const RetailShader::Interface &vertexInterface, Render::VertexLayoutId &outLayout, std::string &error)
{
	const Render::VertexElements elements = Render::Effect_Elements(format);
	std::vector<Render::ShaderInput> shaderInputs;
	shaderInputs.reserve(vertexInterface.inputs.size());
	for (const RetailShader::VertexInput &input : vertexInterface.inputs)
	{
		Render::VertexUsage usage = Render::VertexUsage::Position;
		if (!Render::Usage_From_D3D(input.usage, usage))
		{
			error = "unsupported terrain shader input usage";
			return false;
		}
		shaderInputs.push_back({input.location, usage, input.usageIndex});
	}
	Render::VertexLayoutDesc layoutDesc;
	if (!Render::Effect_Layout(elements, shaderInputs, layoutDesc))
	{
		error = "terrain vertex shader inputs do not match effect layout";
		return false;
	}
	outLayout = cache.Layout(layoutDesc);
	if (!outLayout)
	{
		error = "failed to create terrain effect vertex layout";
		return false;
	}
	return true;
}
}

bool Compute_Terrain_Viewport(const W3DLayerTerrainViewportInput &input,
	Render::Viewport &viewport, Render::ScissorRect &scissor)
{
	if (input.targetWidth <= 0 || input.targetHeight <= 0)
		return false;
	const Render::ViewportPixels pixels = Render::Camera_Viewport(
		input.minX, input.minY, input.maxX, input.maxY, input.targetWidth, input.targetHeight);
	if (pixels.width == 0 || pixels.height == 0)
		return false;
	viewport.x = static_cast<float>(pixels.x);
	viewport.y = static_cast<float>(pixels.y);
	viewport.width = static_cast<float>(pixels.width);
	viewport.height = static_cast<float>(pixels.height);
	viewport.minDepth = input.minDepth;
	viewport.maxDepth = input.maxDepth;
	scissor.x = static_cast<std::int32_t>(pixels.x);
	scissor.y = static_cast<std::int32_t>(pixels.y);
	scissor.width = static_cast<std::uint32_t>(pixels.width);
	scissor.height = static_cast<std::uint32_t>(pixels.height);
	return true;
}

void Transpose_D3D_Projection(const float (&d3dProjectionColMajor)[4][4], float zNear, float zFar,
	int zBias, float (&outRowMajor)[4][4])
{
	for (unsigned r = 0; r < 4; ++r)
		for (unsigned c = 0; c < 4; ++c)
			outRowMajor[r][c] = d3dProjectionColMajor[c][r];
	if (zBias != 0 && zNear != zFar)
		Render::Apply_Z_Bias(&outRowMajor[0][0], zBias, zNear, zFar);
}

void Compute_D3D_Projection_From_WW(const float (&wwProjectionColMajor)[4][4], float zNear, float zFar,
	bool perspective, int zBias, float (&outRowMajor)[4][4])
{
	float remapped[4][4] = {};
	std::memcpy(remapped, wwProjectionColMajor, sizeof(remapped));
	if (zFar != zNear)
	{
		const float oozdiff = static_cast<float>(1.0 / (zFar - zNear));
		if (perspective)
		{
			remapped[2][2] = -(zFar) * oozdiff;
			remapped[2][3] = -(zFar * zNear) * oozdiff;
		}
		else
		{
			remapped[2][2] = -oozdiff;
			remapped[2][3] = -zNear * oozdiff;
		}
	}
	Transpose_D3D_Projection(remapped, zNear, zFar, zBias, outRowMajor);
}

bool Compute_Shroud_Projection_Matrix(const float (&inverseView)[4][4],
	const W3DLayerShroudProjectionInput &input, float (&outMatrix)[4][4])
{
	if (input.cellWidth <= 0.0f || input.cellHeight <= 0.0f || input.textureWidth <= 0 || input.textureHeight <= 0)
		return false;
	const float xoffset = input.hasMap ? (-input.drawOriginX + input.cellWidth) : 0.0f;
	const float yoffset = input.hasMap ? (-input.drawOriginY + input.cellHeight) : 0.0f;
	const float scaleX = 1.0f / (input.cellWidth * static_cast<float>(input.textureWidth));
	const float scaleY = 1.0f / (input.cellHeight * static_cast<float>(input.textureHeight));
	float offset[4][4] = {};
	float scale[4][4] = {};
	float temp[4][4] = {};
	Make_Translation_RowMajor(xoffset, yoffset, 0.0f, offset);
	Make_Scaling_RowMajor(scaleX, scaleY, 1.0f, scale);
	Multiply_RowMajor(inverseView, offset, temp);
	Multiply_RowMajor(temp, scale, outMatrix);
	return true;
}

void Compute_Noise1_Projection_Matrix(const float (&inverseView)[4][4],
	const std::array<float, 4> &cloudUV, float (&outMatrix)[4][4])
{
	float scale[4][4] = {};
	float offset[4][4] = {};
	float temp[4][4] = {};
	Make_Scaling_RowMajor(cloudUV[0], cloudUV[1], 1.0f, scale);
	Make_Translation_RowMajor(cloudUV[2], cloudUV[3], 0.0f, offset);
	Multiply_RowMajor(inverseView, scale, temp);
	Multiply_RowMajor(temp, offset, outMatrix);
}

void Compute_Noise2_Projection_Matrix(const float (&inverseView)[4][4],
	const W3DLayerNoise2ProjectionInput &input, float (&outMatrix)[4][4])
{
	float scale[4][4] = {};
	if (input.macroStretched)
	{
		const int border = 2 * input.borderSize;
		const float width = static_cast<float>(input.xExtent - border - 1) * input.mapXYFactor;
		const float height = static_cast<float>(input.yExtent - border - 1) * input.mapXYFactor;
		if (width > 0.0f && height > 0.0f)
		{
			Make_Scaling_RowMajor(1.0f / width, 1.0f / height, 1.0f, scale);
			Multiply_RowMajor(inverseView, scale, outMatrix);
			return;
		}
	}
	const float stretchFactor = 1.0f / (63.0f * input.mapXYFactor / 2.0f);
	const float repeat = input.hasRetailEnvironment ? (1.0f / 660.0f) : stretchFactor;
	Make_Scaling_RowMajor(repeat, repeat, 1.0f, scale);
	Multiply_RowMajor(inverseView, scale, outMatrix);
}

void Box_Filter_A1R5G5B5_Mip(const std::uint16_t *source, std::uint32_t sourceWidth, std::uint32_t sourceHeight,
	std::uint16_t *destination)
{
	const std::uint32_t dstWidth = std::max(1u, sourceWidth >> 1);
	const std::uint32_t dstHeight = std::max(1u, sourceHeight >> 1);
	for (std::uint32_t y = 0; y < dstHeight; ++y)
	{
		const std::uint32_t sy0 = std::min(y * 2, sourceHeight - 1);
		const std::uint32_t sy1 = std::min(sy0 + 1, sourceHeight - 1);
		for (std::uint32_t x = 0; x < dstWidth; ++x)
		{
			const std::uint32_t sx0 = std::min(x * 2, sourceWidth - 1);
			const std::uint32_t sx1 = std::min(sx0 + 1, sourceWidth - 1);
			const std::uint16_t p00 = source[sy0 * sourceWidth + sx0];
			const std::uint16_t p10 = source[sy0 * sourceWidth + sx1];
			const std::uint16_t p01 = source[sy1 * sourceWidth + sx0];
			const std::uint16_t p11 = source[sy1 * sourceWidth + sx1];
			const std::uint32_t r = (((p00 >> 10) & 0x1fu) + ((p10 >> 10) & 0x1fu) +
				((p01 >> 10) & 0x1fu) + ((p11 >> 10) & 0x1fu) + 2u) >> 2;
			const std::uint32_t g = (((p00 >> 5) & 0x1fu) + ((p10 >> 5) & 0x1fu) +
				((p01 >> 5) & 0x1fu) + ((p11 >> 5) & 0x1fu) + 2u) >> 2;
			const std::uint32_t b = ((p00 & 0x1fu) + (p10 & 0x1fu) +
				(p01 & 0x1fu) + (p11 & 0x1fu) + 2u) >> 2;
			const std::uint32_t a = ((p00 >> 15) + (p10 >> 15) + (p01 >> 15) + (p11 >> 15)) >= 2u ? 1u : 0u;
			destination[y * dstWidth + x] = static_cast<std::uint16_t>((a << 15) | (r << 10) | (g << 5) | b);
		}
	}
}

W3DLayerTerrainAtlas Create_Terrain_Atlas(Render::Device &device, std::uint32_t width, std::uint32_t height,
	std::uint32_t levels, const std::uint16_t *level0, bool usePacked16, std::string *error)
{
	W3DLayerTerrainAtlas result;
	if (!level0 || width == 0 || height == 0 || levels == 0)
	{
		Safe_Error(error, "invalid terrain atlas dimensions");
		return result;
	}
	Render::Capabilities caps = device.Caps();
	caps.packed16 = usePacked16 && caps.packed16;

	Render::TextureRequest request;
	request.width = width;
	request.height = height;
	request.requestedLevels = levels;
	request.legacyFormat = Render::LegacyFormat::A1R5G5B5;
	request.role = Render::TextureRole::Sampled;
	request.copySource = true;
	request.copyDestination = true;
	request.label = usePacked16 ? "terrain atlas packed16" : "terrain atlas expanded";

	Render::TexturePlan plan;
	std::string planError;
	if (!Render::Build_Texture_Plan(request, caps, plan, &planError))
	{
		Safe_Error(error, planError);
		return result;
	}
	const Render::TextureId texture = device.Create_Texture(plan.desc);
	if (!texture)
	{
		Safe_Error(error, "device refused terrain atlas creation");
		return result;
	}

	std::vector<std::vector<std::uint16_t>> mipPixels(plan.desc.levels);
	mipPixels[0].assign(level0, level0 + static_cast<std::size_t>(width) * height);
	std::uint32_t mipW = width;
	std::uint32_t mipH = height;
	for (std::uint32_t level = 1; level < plan.desc.levels; ++level)
	{
		const std::uint32_t nextW = std::max(1u, mipW >> 1);
		const std::uint32_t nextH = std::max(1u, mipH >> 1);
		mipPixels[level].resize(static_cast<std::size_t>(nextW) * nextH);
		Box_Filter_A1R5G5B5_Mip(mipPixels[level - 1].data(), mipW, mipH, mipPixels[level].data());
		mipW = nextW;
		mipH = nextH;
	}

	Render::DirtyRectAccumulator dirty =
		Render::DirtyRectAccumulator::From_Texture_Source(plan.desc, Render::LegacyFormat::A1R5G5B5);
	dirty.Mark_All();

	std::vector<Render::DirtyUploadRegion> uploads;
	if (!dirty.Build_Upload_Regions(Render::LegacyFormat::A1R5G5B5, uploads, nullptr, 0, false, &planError))
	{
		device.Release_Texture(texture);
		Safe_Error(error, planError);
		return result;
	}

	for (const Render::DirtyUploadRegion &upload : uploads)
	{
		const std::uint32_t level = upload.region.level;
		const std::uint32_t levelWidth = std::max(1u, width >> level);
		std::vector<std::uint8_t> staging(upload.destinationLayout.totalBytes);
		Render::ConvertSubresourceDesc convert;
		convert.sourceFormat = Render::LegacyFormat::A1R5G5B5;
		convert.width = upload.region.width;
		convert.height = upload.region.height;
		convert.depth = 1;
		convert.source = mipPixels[level].data() + static_cast<std::size_t>(upload.region.y) * levelWidth + upload.region.x;
		convert.sourceRowPitch = levelWidth * sizeof(std::uint16_t);
		convert.destination = staging.data();
		convert.destinationRowPitch = upload.destinationLayout.rowBytes;
		convert.options.supportsPacked16 = caps.packed16;
		if (!Render::Convert_Subresource(convert))
		{
			device.Release_Texture(texture);
			Safe_Error(error, "terrain atlas mip conversion failed");
			return result;
		}
		device.Upload_Texture(texture, upload.region, staging.data(), upload.destinationLayout.rowBytes, 0);
	}

	result.texture = texture;
	result.format = plan.desc.format;
	result.width = plan.desc.width;
	result.height = plan.desc.height;
	result.levels = plan.desc.levels;
	result.totalBytes = plan.totalDestinationBytes;
	return result;
}

bool Upload_Shroud_Dirty_Rect(Render::Device &device, Render::TextureId shroudTexture,
	Render::LegacyFormat sourceFormat, std::uint32_t textureWidth, std::uint32_t textureHeight,
	const Render::TextureRegion &dirtyRect, const void *fullCpuBuffer, std::uint32_t fullRowPitch,
	std::string *error)
{
	if (!shroudTexture || !fullCpuBuffer || textureWidth == 0 || textureHeight == 0)
	{
		Safe_Error(error, "invalid shroud dirty rect arguments");
		return false;
	}
	Render::TextureRequest request;
	request.width = textureWidth;
	request.height = textureHeight;
	request.requestedLevels = 1;
	request.legacyFormat = sourceFormat;
	request.role = Render::TextureRole::Sampled;
	request.copyDestination = true;
	Render::TexturePlan plan;
	std::string planError;
	if (!Render::Build_Texture_Plan(request, device.Caps(), plan, &planError))
	{
		Safe_Error(error, planError);
		return false;
	}
	Render::DirtyRectAccumulator dirty = Render::DirtyRectAccumulator::From_Texture_Source(plan.desc, sourceFormat);
	if (!dirty.Mark_Region(dirtyRect))
	{
		Safe_Error(error, "shroud dirty region out of bounds");
		return false;
	}
	const Render::SourceSubresourcePitch pitch{fullRowPitch, 0};
	std::vector<Render::DirtyUploadRegion> uploads;
	if (!dirty.Build_Upload_Regions(sourceFormat, uploads, &pitch, 1, false, &planError))
	{
		Safe_Error(error, planError);
		return false;
	}
	const auto *baseBytes = static_cast<const std::uint8_t *>(fullCpuBuffer);
	for (const Render::DirtyUploadRegion &upload : uploads)
	{
		std::vector<std::uint8_t> staging(upload.destinationLayout.totalBytes);
		Render::ConvertSubresourceDesc convert;
		convert.sourceFormat = sourceFormat;
		convert.width = upload.region.width;
		convert.height = upload.region.height;
		convert.depth = 1;
		convert.source = baseBytes + upload.sourceByteOffset;
		convert.sourceRowPitch = fullRowPitch;
		convert.destination = staging.data();
		convert.destinationRowPitch = upload.destinationLayout.rowBytes;
		convert.options.supportsPacked16 = device.Caps().packed16;
		if (!Render::Convert_Subresource(convert))
		{
			Safe_Error(error, "shroud dirty rect conversion failed");
			return false;
		}
		device.Upload_Texture(shroudTexture, upload.region, staging.data(), upload.destinationLayout.rowBytes, 0);
	}
	return true;
}

W3DLayerTerrainDraw::W3DLayerTerrainDraw(Render::Device &device, const W3DLayerRenderCache &cache)
	: Layer(device), Cache(cache)
{
}

W3DLayerTerrainDraw::~W3DLayerTerrainDraw()
{
	for (VegetationBatchBuffer &batch : VegetationBatches)
	{
		if (batch.vertices)
			Layer.Release_Buffer(batch.vertices);
		if (batch.indices)
			Layer.Release_Buffer(batch.indices);
		batch = {};
	}
	if (WhiteTexture)
		Layer.Release_Texture(WhiteTexture);
	WhiteTexture = {};
}

void W3DLayerTerrainDraw::Ensure_White_Texture()
{
	if (WhiteTexture)
		return;
	Render::TextureDesc desc;
	desc.format = Render::PixelFormat::BGRA8;
	desc.width = 1;
	desc.height = 1;
	desc.levels = 1;
	desc.usage = Render::TextureUsage::Sampled | Render::TextureUsage::CopyDestination;
	desc.label = "terrain effect white";
	WhiteTexture = Layer.Create_Texture(desc);
	if (!WhiteTexture)
		return;
	const std::uint8_t white[4] = {255, 255, 255, 255};
	Render::TextureRegion region;
	region.width = 1;
	region.height = 1;
	Layer.Upload_Texture(WhiteTexture, region, white, 4, 0);
}

void W3DLayerTerrainDraw::Begin(const Render::TargetFormats &formats, const Render::Viewport &viewport,
	const Render::ScissorRect &scissor)
{
	Targets = formats;
	CurrentViewport = viewport;
	CurrentScissor = scissor;
	Active = true;
}

void W3DLayerTerrainDraw::Set_Viewport(const Render::Viewport &viewport, const Render::ScissorRect &scissor)
{
	CurrentViewport = viewport;
	CurrentScissor = scissor;
}

void W3DLayerTerrainDraw::End()
{
	Active = false;
}

bool W3DLayerTerrainDraw::Build_Terrain_Variant(const RetailFX::Effect &effect, const RetailFX::Pass &pass,
	bool shadowVariant, TerrainVariant &out, std::string *error)
{
	std::string localError;
	out = {};

	RetailFX::Pass filteredPass;
	filteredPass.name = pass.name;
	std::optional<RetailFX::Program> vertexProgram;
	std::optional<RetailFX::Program> pixelProgram;

	for (const RetailFX::State &state : pass.states)
	{
		if (state.operation == 146 || state.operation == 147)
		{
			const bool vertex = state.operation == 146;
			const auto expectedType = vertex ? RetailFX::ValueType::VertexShader : RetailFX::ValueType::PixelShader;
			if (state.value.type != expectedType)
			{
				Safe_Error(error, "terrain effect shader state type mismatch");
				return false;
			}
			const std::vector<std::uint8_t> *bytes = &state.resource;
			if (state.resourceUsage == RetailFX::ResourceUsage::ArraySelector)
			{
				if (vertex || state.parameterReference != "PSDefault_Array")
				{
					Safe_Error(error, "unexpected terrain shader array selector");
					return false;
				}
				const unsigned variantIndex = shadowVariant ? 9u : 4u;
				const auto param = std::find_if(effect.parameters.begin(), effect.parameters.end(),
					[&](const RetailFX::Parameter &item) { return item.value.name == state.parameterReference; });
				if (param == effect.parameters.end() || param->value.elements.size() <= variantIndex)
				{
					Safe_Error(error, "terrain effect missing PSDefault_Array variant");
					return false;
				}
				const auto objectIndex = param->value.elements[variantIndex].object;
				if (!objectIndex || *objectIndex >= effect.objects.size())
				{
					Safe_Error(error, "terrain effect PSDefault_Array object missing");
					return false;
				}
				bytes = &effect.objects[*objectIndex];
			}
			else if (state.resourceUsage != RetailFX::ResourceUsage::Program)
			{
				Safe_Error(error, "unsupported terrain shader resource usage");
				return false;
			}
			auto program = RetailFX::readProgram(*bytes, vertex);
			if (!program)
			{
				Safe_Error(error, vertex ? "unreadable terrain vertex shader" : "unreadable terrain pixel shader");
				return false;
			}
			if (vertex)
				vertexProgram = std::move(*program);
			else
				pixelProgram = std::move(*program);
			continue;
		}
		if (state.resourceUsage == RetailFX::ResourceUsage::Program && (state.operation == 3 || state.operation == 13))
			continue;
		filteredPass.states.push_back(state);
	}

	if (!vertexProgram || !pixelProgram || vertexProgram->tokens.empty() || pixelProgram->tokens.empty())
	{
		Safe_Error(error, "terrain effect missing vertex or pixel shader");
		return false;
	}

	const auto prepared = RetailFX::preparePass(filteredPass, localError);
	if (!prepared)
	{
		Safe_Error(error, localError);
		return false;
	}
	const auto parameterDefault = [&](std::string_view name) -> std::optional<RetailFX::ParameterValue> {
		for (const RetailFX::Parameter &item : effect.parameters)
			if (item.value.name == name)
				return RetailFX::ParameterValue{RetailFX::stateValueType(item.value.type), item.value.words};
		return std::nullopt;
	};
	const auto record = RetailFX::evaluatePass(*prepared,
		[](const RetailFX::Binding &, std::span<RetailFX::Register>, std::span<int>) {}, parameterDefault, localError);
	if (!record)
	{
		Safe_Error(error, localError);
		return false;
	}

	for (const RetailFX::Binding &binding : pixelProgram->bindings)
	{
		if (binding.bank != 3)
			continue;
		const auto param = std::find_if(effect.parameters.begin(), effect.parameters.end(),
			[&](const RetailFX::Parameter &item) { return item.value.name == binding.name; });
		if (param == effect.parameters.end() || binding.count != 1)
		{
			Safe_Error(error, "terrain effect missing sampler parameter " + binding.name);
			return false;
		}
		const auto inputs = RetailFX::stateInputs(param->value.samplerStates, localError);
		if (!inputs)
		{
			Safe_Error(error, localError);
			return false;
		}
		std::vector<RetailShader::StateNote> notes;
		std::vector<RetailShader::DeferredState> deferred;
		const RetailShader::SamplerState samplerState = RetailShader::decodeSampler(*inputs, notes, deferred);
		if (!deferred.empty() || samplerState.texture.empty())
		{
			Safe_Error(error, "terrain effect invalid sampler " + binding.name);
			return false;
		}
		const Render::SamplerId sampler = Layer.Create_Sampler(RetailPass::samplerFor(samplerState));
		if (!sampler)
		{
			Safe_Error(error, "failed to create terrain effect sampler " + binding.name);
			return false;
		}
		EffectSampler entry;
		entry.slot = binding.first;
		entry.texture = samplerState.texture;
		entry.sampler = sampler;
		entry.whiteFallback = samplerState.texture == "ShroudTexture";
		out.samplers.push_back(std::move(entry));
	}

	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	const auto vertexTranslation = RetailShader::translate(vertexProgram->tokens, options, localError);
	if (!vertexTranslation || vertexTranslation->spirv.empty())
	{
		Safe_Error(error, localError);
		return false;
	}
	const auto pixelTranslation = RetailShader::translate(pixelProgram->tokens, options, localError);
	if (!pixelTranslation || pixelTranslation->spirv.empty())
	{
		Safe_Error(error, localError);
		return false;
	}

	const Render::EffectVertexFormat layoutFormat =
		shadowVariant ? Render::EffectVertexFormat::ShadowTerrain : Render::EffectVertexFormat::Terrain;
	if (!Build_Effect_Vertex_Layout(Cache, layoutFormat, vertexTranslation->shaderInterface, out.vertexLayout, localError))
	{
		Safe_Error(error, localError);
		return false;
	}

	out.vertexShader = Cache.Shader(Render::ShaderStage::Vertex, RetailShader::bytecodeHash(vertexProgram->tokens),
		*vertexTranslation, shadowVariant ? "terrain shadow vs" : "terrain plain vs", &localError);
	if (!out.vertexShader)
	{
		out = {};
		Safe_Error(error, localError);
		return false;
	}

	out.pixelShader = Cache.Shader(Render::ShaderStage::Pixel, RetailShader::bytecodeHash(pixelProgram->tokens),
		*pixelTranslation, shadowVariant ? "terrain shadow ps" : "terrain plain ps", &localError);
	if (!out.pixelShader)
	{
		out = {};
		Safe_Error(error, localError);
		return false;
	}

	out.vertexProgram = std::move(*vertexProgram);
	out.pixelProgram = std::move(*pixelProgram);
	out.vertexInterface = vertexTranslation->shaderInterface;
	out.pixelInterface = pixelTranslation->shaderInterface;
	out.passState = record->state;
	out.ready = true;
	return true;
}

bool W3DLayerTerrainDraw::Configure_Terrain_Effect(const RetailFX::Effect &effect, std::string *error)
{
	PlainTerrain = {};
	ShadowTerrain = {};
	Ensure_White_Texture();

	const auto technique = std::find_if(effect.techniques.begin(), effect.techniques.end(),
		[](const RetailFX::Technique &item) { return item.name == "Default"; });
	if (technique == effect.techniques.end() || technique->passes.size() != 1)
	{
		Safe_Error(error, "terrain effect missing single-pass Default technique");
		return false;
	}

	std::string plainError;
	std::string shadowError;
	const bool plainOk = Build_Terrain_Variant(effect, technique->passes.front(), false, PlainTerrain, &plainError);
	const bool shadowOk = Build_Terrain_Variant(effect, technique->passes.front(), true, ShadowTerrain, &shadowError);
	if (!plainOk && !shadowOk)
	{
		Safe_Error(error, plainError.empty() ? shadowError : plainError);
		return false;
	}
	return true;
}

bool W3DLayerTerrainDraw::Terrain_Effect_Ready(bool shadowPass) const
{
	return shadowPass ? ShadowTerrain.ready : PlainTerrain.ready;
}

bool W3DLayerTerrainDraw::Draw_Retail_Terrain(const W3DLayerRetailTerrainCall &call, std::string *error)
{
	const TerrainVariant &variant = call.shadowPass ? ShadowTerrain : PlainTerrain;
	if (!Active || !variant.ready || !call.quadIndices || call.blocks.empty() || !call.setBinding || !call.getTexture)
	{
		Safe_Error(error, "retail terrain draw inactive or incomplete");
		return false;
	}
	if (!call.thirdIndices.empty() && (!call.thirdAtlas || call.thirdVertices.empty()))
	{
		Safe_Error(error, "retail terrain third pass missing vertices or atlas");
		return false;
	}

	RetailFX::Registers vertexRegs;
	RetailFX::Registers pixelRegs;
	if (!RetailFX::fillRegisters(variant.vertexProgram, call.setBinding, vertexRegs) ||
		!RetailFX::fillRegisters(variant.pixelProgram, call.setBinding, pixelRegs))
	{
		Safe_Error(error, "failed to evaluate terrain effect registers");
		return false;
	}

	RetailShader::Constants vertexConstants;
	RetailShader::Constants pixelConstants;
	Copy_Registers_To_Constants(vertexRegs, vertexConstants);
	Copy_Registers_To_Constants(pixelRegs, pixelConstants);
	RetailPass::fixedUniformsFor(variant.passState, pixelConstants.fixed);
	const Render::UniformBinding vsUniform = Pack_Constants(variant.vertexInterface, vertexConstants);
	const Render::UniformBinding psUniform = Pack_Constants(variant.pixelInterface, pixelConstants);
	if (!vsUniform.buffer || !psUniform.buffer)
	{
		Safe_Error(error, "failed to allocate retail terrain uniforms");
		return false;
	}

	Ensure_White_Texture();
	std::vector<std::pair<std::uint32_t, Render::TextureBinding>> boundTextures;
	boundTextures.reserve(variant.samplers.size());
	Render::SamplerId slot0Sampler;
	for (const EffectSampler &sampler : variant.samplers)
	{
		Render::TextureId texture = sampler.whiteFallback ? WhiteTexture : call.getTexture(sampler.texture);
		if (!texture && sampler.texture == "CloudTexture")
			texture = WhiteTexture;
		if (!texture)
		{
			Safe_Error(error, "missing retail terrain texture " + sampler.texture);
			return false;
		}
		if (sampler.slot == 0)
			slot0Sampler = sampler.sampler;
		boundTextures.push_back({sampler.slot, Render::TextureBinding{texture, sampler.sampler}});
	}

	Render::PipelineDesc baseDesc;
	baseDesc.vertexShader = variant.vertexShader;
	baseDesc.pixelShader = variant.pixelShader;
	baseDesc.vertexLayout = variant.vertexLayout;
	baseDesc.targets = Targets;
	baseDesc.topology = Render::Topology::TriangleList;
	baseDesc.label = call.shadowPass ? "terrain retail shadow base" : "terrain retail base";
	std::vector<RetailPass::Issue> issues;
	baseDesc = RetailPass::pipelineFor(variant.passState, baseDesc, &issues);
	if (!issues.empty())
	{
		Safe_Error(error, issues.front().reason);
		return false;
	}
	baseDesc.blend[0].enabled = false;
	baseDesc.blend[0].writeMask = Render::ColorWriteRed | Render::ColorWriteGreen | Render::ColorWriteBlue;
	baseDesc.depthStencil.depthWrite = false;
	baseDesc.raster.depthBias = true;

	std::string localError;
	const Render::PipelineId basePipeline = Cache.Pipeline(baseDesc, &localError);
	if (!basePipeline)
	{
		Safe_Error(error, localError);
		return false;
	}

	const bool hasBlendBlocks = std::any_of(call.blocks.begin(), call.blocks.end(),
		[](const W3DLayerTerrainBlockDraw &block) { return block.blendVertices && block.blendIndexCount > 0; });
	const bool needsBlendPipeline = hasBlendBlocks || !call.thirdIndices.empty();
	Render::PipelineId blendPipeline;
	if (needsBlendPipeline)
	{
		Render::PipelineDesc blendDesc = baseDesc;
		blendDesc.blend[0].enabled = true;
		blendDesc.blend[0].sourceColor = Render::BlendFactor::SourceAlpha;
		blendDesc.blend[0].destinationColor = Render::BlendFactor::InverseSourceAlpha;
		blendDesc.blend[0].colorOperation = Render::BlendOperation::Add;
		blendDesc.blend[0].sourceAlpha = Render::BlendFactor::SourceAlpha;
		blendDesc.blend[0].destinationAlpha = Render::BlendFactor::InverseSourceAlpha;
		blendDesc.blend[0].alphaOperation = Render::BlendOperation::Add;
		blendDesc.blend[0].writeMask = Render::ColorWriteRed | Render::ColorWriteGreen | Render::ColorWriteBlue;
		blendDesc.label = call.shadowPass ? "terrain retail shadow blend" : "terrain retail blend";
		blendPipeline = Cache.Pipeline(blendDesc, &localError);
		if (!blendPipeline)
		{
			Safe_Error(error, localError);
			return false;
		}
	}

	const Render::DepthBias terrainBias{Retail_Terrain_Depth_Bias(Targets.depth), 0.0f, 0.0f};
	Layer.Set_Pipeline(basePipeline);
	Layer.Set_Viewport(CurrentViewport);
	Layer.Set_Scissor(CurrentScissor);
	Layer.Set_Depth_Bias(terrainBias);
	Layer.Set_Uniforms(Render::ShaderStage::Vertex, vsUniform);
	Layer.Set_Uniforms(Render::ShaderStage::Pixel, psUniform);
	for (const auto &[slot, binding] : boundTextures)
		Layer.Set_Textures(Render::ShaderStage::Pixel, slot, &binding, 1);
	Layer.Set_Index_Buffer(call.quadIndices, 0, Render::IndexFormat::UInt32);

	for (const W3DLayerTerrainBlockDraw &block : call.blocks)
	{
		if (!block.baseVertices || block.baseIndexCount == 0)
			continue;
		const Render::VertexBufferBinding vb{block.baseVertices, 0};
		Layer.Set_Vertex_Buffers(0, &vb, 1);
		Render::DrawIndexedArguments args;
		args.indexCount = block.baseIndexCount;
		Layer.Draw_Indexed(args);
		++FrameCounts.terrainBaseDraws;
	}

	if (needsBlendPipeline)
	{
		Layer.Set_Pipeline(blendPipeline);
		Layer.Set_Viewport(CurrentViewport);
		Layer.Set_Scissor(CurrentScissor);
		Layer.Set_Depth_Bias(terrainBias);
		Layer.Set_Uniforms(Render::ShaderStage::Vertex, vsUniform);
		Layer.Set_Uniforms(Render::ShaderStage::Pixel, psUniform);
		for (const auto &[slot, binding] : boundTextures)
			Layer.Set_Textures(Render::ShaderStage::Pixel, slot, &binding, 1);
		Layer.Set_Index_Buffer(call.quadIndices, 0, Render::IndexFormat::UInt32);

		for (const W3DLayerTerrainBlockDraw &block : call.blocks)
		{
			if (!block.blendVertices || block.blendIndexCount == 0)
				continue;
			const Render::VertexBufferBinding vb{block.blendVertices, 0};
			Layer.Set_Vertex_Buffers(0, &vb, 1);
			Render::DrawIndexedArguments args;
			args.indexCount = block.blendIndexCount;
			Layer.Draw_Indexed(args);
			++FrameCounts.terrainBlendDraws;
		}

		if (!call.thirdIndices.empty())
		{
			const auto vbBytes = static_cast<std::uint32_t>(call.thirdVertices.size_bytes());
			const auto ibBytes = static_cast<std::uint32_t>(call.thirdIndices.size_bytes());
			const Render::TransientAllocation thirdVb = Layer.Allocate_Transient(Render::BufferUsage::Vertex, vbBytes);
			const Render::TransientAllocation thirdIb = Layer.Allocate_Transient(Render::BufferUsage::Index, ibBytes);
			if (!thirdVb || !thirdIb || !slot0Sampler)
			{
				Safe_Error(error, "failed to allocate retail terrain third pass buffers");
				return false;
			}
			std::memcpy(thirdVb.cpu, call.thirdVertices.data(), vbBytes);
			std::memcpy(thirdIb.cpu, call.thirdIndices.data(), ibBytes);
			const Render::TextureBinding thirdBinding{call.thirdAtlas, slot0Sampler};
			Layer.Set_Textures(Render::ShaderStage::Pixel, 0, &thirdBinding, 1);
			const Render::VertexBufferBinding vb{thirdVb.buffer, thirdVb.offset};
			Layer.Set_Vertex_Buffers(0, &vb, 1);
			Layer.Set_Index_Buffer(thirdIb.buffer, thirdIb.offset, Render::IndexFormat::UInt32);
			Render::DrawIndexedArguments args;
			args.indexCount = static_cast<std::uint32_t>(call.thirdIndices.size());
			Layer.Draw_Indexed(args);
			++FrameCounts.terrainThirdDraws;
		}
	}

	Layer.Set_Depth_Bias({});
	return true;
}

bool W3DLayerTerrainDraw::Build_Vegetation_Variant(const RetailFX::Effect &effect, const RetailFX::Pass &pass,
	TerrainVariant &out, std::string *error)
{
	std::string localError;
	out = {};

	RetailFX::Pass filteredPass;
	filteredPass.name = pass.name;
	std::optional<RetailFX::Program> vertexProgram;
	std::optional<RetailFX::Program> pixelProgram;

	for (const RetailFX::State &state : pass.states)
	{
		if (state.operation == 146 || state.operation == 147)
		{
			const bool vertex = state.operation == 146;
			const auto expectedType = vertex ? RetailFX::ValueType::VertexShader : RetailFX::ValueType::PixelShader;
			if (state.value.type != expectedType)
			{
				Safe_Error(error, "vegetation effect shader state type mismatch");
				return false;
			}
			const std::vector<std::uint8_t> *bytes = &state.resource;
			if (state.resourceUsage == RetailFX::ResourceUsage::ArraySelector)
			{
				if (vertex || state.parameterReference != "PS_Array")
				{
					Safe_Error(error, "unexpected vegetation shader array selector");
					return false;
				}
				const auto param = std::find_if(effect.parameters.begin(), effect.parameters.end(),
					[&](const RetailFX::Parameter &item) { return item.value.name == state.parameterReference; });
				if (param == effect.parameters.end() || param->value.elements.empty())
				{
					Safe_Error(error, "vegetation effect missing PS_Array[0]");
					return false;
				}
				const auto objectIndex = param->value.elements[0].object;
				if (!objectIndex || *objectIndex >= effect.objects.size())
				{
					Safe_Error(error, "vegetation effect PS_Array[0] object missing");
					return false;
				}
				bytes = &effect.objects[*objectIndex];
			}
			else if (state.resourceUsage != RetailFX::ResourceUsage::Program)
			{
				Safe_Error(error, "unsupported vegetation shader resource usage");
				return false;
			}
			auto program = RetailFX::readProgram(*bytes, vertex);
			if (!program)
			{
				Safe_Error(error, vertex ? "unreadable vegetation vertex shader" : "unreadable vegetation pixel shader");
				return false;
			}
			if (vertex)
				vertexProgram = std::move(*program);
			else
				pixelProgram = std::move(*program);
			continue;
		}
		if (state.resourceUsage == RetailFX::ResourceUsage::Program && state.operation == 13)
			continue;
		filteredPass.states.push_back(state);
	}

	if (!vertexProgram || !pixelProgram || vertexProgram->tokens.empty() || pixelProgram->tokens.empty())
	{
		Safe_Error(error, "vegetation effect missing vertex or pixel shader");
		return false;
	}

	const auto prepared = RetailFX::preparePass(filteredPass, localError);
	if (!prepared)
	{
		Safe_Error(error, localError);
		return false;
	}
	const auto parameterDefault = [&](std::string_view name) -> std::optional<RetailFX::ParameterValue> {
		for (const RetailFX::Parameter &item : effect.parameters)
			if (item.value.name == name)
				return RetailFX::ParameterValue{RetailFX::stateValueType(item.value.type), item.value.words};
		return std::nullopt;
	};
	const auto record = RetailFX::evaluatePass(*prepared,
		[](const RetailFX::Binding &, std::span<RetailFX::Register>, std::span<int>) {}, parameterDefault, localError);
	if (!record)
	{
		Safe_Error(error, localError);
		return false;
	}

	for (const RetailFX::Binding &binding : pixelProgram->bindings)
	{
		if (binding.bank != 3)
			continue;
		const auto param = std::find_if(effect.parameters.begin(), effect.parameters.end(),
			[&](const RetailFX::Parameter &item) { return item.value.name == binding.name; });
		if (param == effect.parameters.end() || binding.count != 1)
		{
			Safe_Error(error, "vegetation effect missing sampler parameter " + binding.name);
			return false;
		}
		const auto inputs = RetailFX::stateInputs(param->value.samplerStates, localError);
		if (!inputs)
		{
			Safe_Error(error, localError);
			return false;
		}
		std::vector<RetailShader::StateNote> notes;
		std::vector<RetailShader::DeferredState> deferred;
		const RetailShader::SamplerState samplerState = RetailShader::decodeSampler(*inputs, notes, deferred);
		if (!deferred.empty() || samplerState.texture.empty())
		{
			Safe_Error(error, "vegetation effect invalid sampler " + binding.name);
			return false;
		}
		const Render::SamplerId sampler = Layer.Create_Sampler(RetailPass::samplerFor(samplerState));
		if (!sampler)
		{
			Safe_Error(error, "failed to create vegetation sampler " + binding.name);
			return false;
		}
		EffectSampler entry;
		entry.slot = binding.first;
		entry.texture = samplerState.texture;
		entry.sampler = sampler;
		entry.samplerState = samplerState;
		entry.whiteFallback = false;
		out.samplers.push_back(std::move(entry));
	}

	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	const auto vertexTranslation = RetailShader::translate(vertexProgram->tokens, options, localError);
	if (!vertexTranslation || vertexTranslation->spirv.empty())
	{
		Safe_Error(error, localError);
		return false;
	}
	const auto pixelTranslation = RetailShader::translate(pixelProgram->tokens, options, localError);
	if (!pixelTranslation || pixelTranslation->spirv.empty())
	{
		Safe_Error(error, localError);
		return false;
	}

	if (!Build_Effect_Vertex_Layout(Cache, Render::EffectVertexFormat::Vegetation, vertexTranslation->shaderInterface,
		out.vertexLayout, localError))
	{
		Safe_Error(error, localError);
		return false;
	}

	out.vertexShader = Cache.Shader(Render::ShaderStage::Vertex, RetailShader::bytecodeHash(vertexProgram->tokens),
		*vertexTranslation, "terrain vegetation vs", &localError);
	if (!out.vertexShader)
	{
		out = {};
		Safe_Error(error, localError);
		return false;
	}

	out.pixelShader = Cache.Shader(Render::ShaderStage::Pixel, RetailShader::bytecodeHash(pixelProgram->tokens),
		*pixelTranslation, "terrain vegetation ps", &localError);
	if (!out.pixelShader)
	{
		out = {};
		Safe_Error(error, localError);
		return false;
	}

	out.vertexProgram = std::move(*vertexProgram);
	out.pixelProgram = std::move(*pixelProgram);
	out.vertexInterface = vertexTranslation->shaderInterface;
	out.pixelInterface = pixelTranslation->shaderInterface;
	out.passState = record->state;
	out.ready = true;
	return true;
}

bool W3DLayerTerrainDraw::Configure_Vegetation_Effect(const RetailFX::Effect &effect, std::string *error)
{
	Vegetation = {};
	Ensure_White_Texture();

	const auto technique = std::find_if(effect.techniques.begin(), effect.techniques.end(),
		[](const RetailFX::Technique &item) { return item.name == "Default"; });
	if (technique == effect.techniques.end() || technique->passes.size() != 1)
	{
		Safe_Error(error, "vegetation effect missing single-pass Default technique");
		return false;
	}
	return Build_Vegetation_Variant(effect, technique->passes.front(), Vegetation, error);
}

bool W3DLayerTerrainDraw::Vegetation_Batch_Current(int batch, std::uint64_t revision, std::uint32_t vertexBytes,
	std::uint32_t indexBytes) const
{
	if (batch < 0 || static_cast<std::size_t>(batch) >= VegetationBatches.size() || revision == 0)
		return false;
	const VegetationBatchBuffer &cached = VegetationBatches[static_cast<std::size_t>(batch)];
	return cached.revision == revision && cached.vertices && cached.indices &&
		cached.vertexCapacity >= vertexBytes && cached.indexCapacity >= indexBytes;
}

bool W3DLayerTerrainDraw::Draw_Retail_Vegetation(const W3DLayerVegetationCall &call, std::string *error)
{
	const std::uint32_t indexCount = call.indexCount ? call.indexCount : static_cast<std::uint32_t>(call.indices.size());
	const bool cachedEligible = call.batch >= 0 &&
		static_cast<std::size_t>(call.batch) < VegetationBatches.size() &&
		call.geometryRevision != 0;
	const bool cacheHit = cachedEligible &&
		VegetationBatches[static_cast<std::size_t>(call.batch)].revision == call.geometryRevision &&
		VegetationBatches[static_cast<std::size_t>(call.batch)].vertices &&
		VegetationBatches[static_cast<std::size_t>(call.batch)].indices;
	if (!Active || !Vegetation.ready || indexCount == 0 || (!cacheHit && (call.vertices.empty() || call.indices.empty())) ||
		!call.setBinding || !call.getTexture)
	{
		Safe_Error(error, "retail vegetation draw inactive or incomplete");
		return false;
	}

	RetailFX::Registers vertexRegs;
	RetailFX::Registers pixelRegs;
	if (!RetailFX::fillRegisters(Vegetation.vertexProgram, call.setBinding, vertexRegs) ||
		!RetailFX::fillRegisters(Vegetation.pixelProgram, call.setBinding, pixelRegs))
	{
		Safe_Error(error, "failed to evaluate vegetation effect registers");
		return false;
	}

	RetailShader::Constants vertexConstants;
	RetailShader::Constants pixelConstants;
	Copy_Registers_To_Constants(vertexRegs, vertexConstants);
	Copy_Registers_To_Constants(pixelRegs, pixelConstants);
	RetailPass::fixedUniformsFor(Vegetation.passState, pixelConstants.fixed);
	const Render::UniformBinding vsUniform = Pack_Constants(Vegetation.vertexInterface, vertexConstants);
	const Render::UniformBinding psUniform = Pack_Constants(Vegetation.pixelInterface, pixelConstants);
	if (!vsUniform.buffer || !psUniform.buffer)
	{
		Safe_Error(error, "failed to allocate vegetation uniforms");
		return false;
	}

	Ensure_White_Texture();
	std::vector<std::pair<std::uint32_t, Render::TextureBinding>> boundTextures;
	boundTextures.reserve(Vegetation.samplers.size());
	for (const EffectSampler &sampler : Vegetation.samplers)
	{
		Render::TextureId texture = call.getTexture(sampler.texture);
		if (!texture && sampler.texture == "CloudTexture")
			texture = WhiteTexture;
		if (!texture)
		{
			Safe_Error(error, "missing retail vegetation texture " + sampler.texture);
			return false;
		}
		Render::SamplerId samplerId = sampler.sampler;
		const std::uint32_t inherited = sampler.slot < call.samplerMaxAnisotropy.size()
			? call.samplerMaxAnisotropy[sampler.slot] : 1u;
		if (inherited > 1u && !sampler.samplerState.maxAnisotropy)
		{
			const auto desc = RetailPass::samplerFor(sampler.samplerState, RetailPass::worldSamplerDefaults(inherited));
			samplerId = Layer.Create_Sampler(desc);
			if (!samplerId)
			{
				Safe_Error(error, "failed to create vegetation sampler " + sampler.texture);
				return false;
			}
		}
		boundTextures.push_back({sampler.slot, Render::TextureBinding{texture, samplerId}});
	}

	Render::PipelineDesc desc;
	desc.vertexShader = Vegetation.vertexShader;
	desc.pixelShader = Vegetation.pixelShader;
	desc.vertexLayout = Vegetation.vertexLayout;
	desc.targets = Targets;
	desc.topology = Render::Topology::TriangleList;
	desc.label = "terrain retail vegetation";
	std::vector<RetailPass::Issue> issues;
	desc = RetailPass::pipelineFor(Vegetation.passState, desc, &issues);
	if (!issues.empty())
	{
		Safe_Error(error, issues.front().reason);
		return false;
	}
	desc.blend[0].enabled = false;
	desc.blend[0].writeMask = Render::ColorWriteRed | Render::ColorWriteGreen | Render::ColorWriteBlue;
	desc.raster.cull = Render::CullMode::None;

	std::string localError;
	const Render::PipelineId pipeline = Cache.Pipeline(desc, &localError);
	if (!pipeline)
	{
		Safe_Error(error, localError);
		return false;
	}

	Render::VertexBufferBinding vertexBinding{};
	Render::BufferId indexBuffer{};
	std::uint32_t indexOffset = 0;
	if (cachedEligible)
	{
		VegetationBatchBuffer &cached = VegetationBatches[static_cast<std::size_t>(call.batch)];
		if (!cacheHit)
		{
			const auto vbBytes = static_cast<std::uint32_t>(call.vertices.size_bytes());
			const auto ibBytes = static_cast<std::uint32_t>(call.indices.size_bytes());
			const bool recreateVb = !cached.vertices || cached.vertexCapacity < vbBytes;
			if (recreateVb)
			{
				if (cached.vertices)
					Layer.Release_Buffer(cached.vertices);
				Render::BufferDesc vbDesc;
				vbDesc.usage = Render::BufferUsage::Vertex;
				vbDesc.bytes = vbBytes;
				vbDesc.initialData = call.vertices.data();
				vbDesc.label = "terrain vegetation vertices";
				cached.vertices = Layer.Create_Buffer(vbDesc);
				cached.vertexCapacity = cached.vertices ? vbBytes : 0;
			}
			else if (call.dirtyVertexEnd > call.dirtyVertexBegin && call.dirtyVertexEnd <= call.vertices.size())
			{
				const auto offset = static_cast<std::uint32_t>(call.dirtyVertexBegin * sizeof(W3DLayerVegetationVertex));
				const auto bytes = static_cast<std::uint32_t>((call.dirtyVertexEnd - call.dirtyVertexBegin) *
					sizeof(W3DLayerVegetationVertex));
				Layer.Update_Buffer(cached.vertices, offset, call.vertices.data() + call.dirtyVertexBegin, bytes);
			}
			else
			{
				Layer.Update_Buffer(cached.vertices, 0, call.vertices.data(), vbBytes);
			}

			const bool recreateIb = !cached.indices || cached.indexCapacity < ibBytes;
			if (recreateIb)
			{
				if (cached.indices)
					Layer.Release_Buffer(cached.indices);
				Render::BufferDesc ibDesc;
				ibDesc.usage = Render::BufferUsage::Index;
				ibDesc.bytes = ibBytes;
				ibDesc.initialData = call.indices.data();
				ibDesc.label = "terrain vegetation indices";
				cached.indices = Layer.Create_Buffer(ibDesc);
				cached.indexCapacity = cached.indices ? ibBytes : 0;
			}
			else if (call.dirtyVertexEnd == 0)
			{
				Layer.Update_Buffer(cached.indices, 0, call.indices.data(), ibBytes);
			}

			if (!cached.vertices || !cached.indices)
			{
				cached.revision = 0;
				Safe_Error(error, "failed to allocate cached vegetation geometry");
				return false;
			}
			cached.revision = call.geometryRevision;
		}
		vertexBinding = {cached.vertices, 0};
		indexBuffer = cached.indices;
	}
	else
	{
		const auto vbBytes = static_cast<std::uint32_t>(call.vertices.size_bytes());
		const auto ibBytes = static_cast<std::uint32_t>(call.indices.size_bytes());
		const Render::TransientAllocation vb = Layer.Allocate_Transient(Render::BufferUsage::Vertex, vbBytes);
		const Render::TransientAllocation ib = Layer.Allocate_Transient(Render::BufferUsage::Index, ibBytes);
		if (!vb || !ib)
		{
			Safe_Error(error, "failed to allocate vegetation geometry");
			return false;
		}
		std::memcpy(vb.cpu, call.vertices.data(), vbBytes);
		std::memcpy(ib.cpu, call.indices.data(), ibBytes);
		vertexBinding = {vb.buffer, vb.offset};
		indexBuffer = ib.buffer;
		indexOffset = ib.offset;
	}

	Layer.Set_Pipeline(pipeline);
	Layer.Set_Viewport(CurrentViewport);
	Layer.Set_Scissor(CurrentScissor);
	Layer.Set_Depth_Bias({});
	Layer.Set_Vertex_Buffers(0, &vertexBinding, 1);
	Layer.Set_Index_Buffer(indexBuffer, indexOffset, Render::IndexFormat::UInt16);
	Layer.Set_Uniforms(Render::ShaderStage::Vertex, vsUniform);
	Layer.Set_Uniforms(Render::ShaderStage::Pixel, psUniform);
	for (const auto &[slot, binding] : boundTextures)
		Layer.Set_Textures(Render::ShaderStage::Pixel, slot, &binding, 1);
	Render::DrawIndexedArguments args;
	args.indexCount = indexCount;
	Layer.Draw_Indexed(args);
	++FrameCounts.vegetationDraws;
	return true;
}

Render::UniformBinding W3DLayerTerrainDraw::Pack_Constants(const RetailShader::Interface &shaderInterface,
	const RetailShader::Constants &constants)
{
	const auto layout = RetailShader::uniformLayout(shaderInterface);
	static thread_local std::vector<std::uint8_t> bytes;
	constants.packInto(layout, bytes);
	const auto size = static_cast<std::uint32_t>(bytes.size());
	const Render::TransientAllocation allocation = Layer.Allocate_Transient(Render::BufferUsage::Uniform, size);
	if (!allocation)
		return {};
	std::memcpy(allocation.cpu, bytes.data(), bytes.size());
	return {allocation.buffer, allocation.offset, size};
}

bool W3DLayerTerrainDraw::Draw_Fixed(const W3DLayerFixedTerrainCall &call, std::string *error)
{
	if (!Active || !call.vertexBuffer || !call.indexBuffer || call.indexCount == 0)
	{
		Safe_Error(error, "terrain fixed draw inactive or missing geometry");
		return false;
	}
	std::string localError;
	std::uint32_t stride = 0;
	auto elements = RetailShader::fvfElements(call.fvf, stride, localError);
	const Render::VertexLayoutId vertexLayout = Cache.Fvf_Layout(call.fvf);
	if (!elements || !vertexLayout)
	{
		Safe_Error(error, localError.empty() ? "unsupported terrain FVF" : localError);
		return false;
	}

	RetailShader::FixedDrawState fixed = call.fixed;
	fixed.elements = std::move(*elements);
	fixed.viewport[0] = CurrentViewport.x;
	fixed.viewport[1] = CurrentViewport.y;
	fixed.viewport[2] = CurrentViewport.width;
	fixed.viewport[3] = CurrentViewport.height;

	const auto vertexKey = RetailShader::fixedVertexKey(fixed, true, localError);
	const auto vertex = vertexKey ? Cache.Fixed_Vertex(*vertexKey, localError) : W3DLayerRenderCache::FixedShader{};
	if (!vertex)
	{
		Safe_Error(error, localError);
		return false;
	}
	const auto pixelKey = RetailShader::fixedPixelKey(fixed, localError);
	const auto pixel = pixelKey ? Cache.Fixed_Pixel(*pixelKey, localError) : W3DLayerRenderCache::FixedShader{};
	if (!pixel)
	{
		Safe_Error(error, localError);
		return false;
	}

	Render::PipelineDesc desc;
	desc.vertexShader = vertex.id;
	desc.pixelShader = pixel.id;
	desc.vertexLayout = vertexLayout;
	desc.targets = Targets;
	desc.blend[0] = call.blend;
	desc.depthStencil = call.depthStencil;
	desc.raster = call.raster;
	desc.topology = call.topology;
	desc.label = call.label;
	const Render::PipelineId pipeline = Cache.Pipeline(desc, &localError);
	if (!pipeline)
	{
		Safe_Error(error, localError);
		return false;
	}

	RetailShader::Constants vertexConstants;
	RetailShader::Constants pixelConstants;
	RetailShader::fixedVertexConstants(fixed, vertexConstants);
	RetailShader::fixedPixelConstants(fixed, pixelConstants);
	const Render::UniformBinding vsUniform = Pack_Constants(*vertex.layout, vertexConstants);
	const Render::UniformBinding psUniform = Pack_Constants(*pixel.layout, pixelConstants);
	if (!vsUniform.buffer || !psUniform.buffer)
	{
		Safe_Error(error, "failed to allocate terrain fixed uniforms");
		return false;
	}

	Layer.Set_Pipeline(pipeline);
	Layer.Set_Viewport(CurrentViewport);
	Layer.Set_Scissor(CurrentScissor);
	Layer.Set_Depth_Bias({});
	const Render::VertexBufferBinding vertexBinding{call.vertexBuffer, call.vertexOffset};
	Layer.Set_Vertex_Buffers(0, &vertexBinding, 1);
	Layer.Set_Index_Buffer(call.indexBuffer, call.indexOffset, call.indexFormat);
	Layer.Set_Uniforms(Render::ShaderStage::Vertex, vsUniform);
	Layer.Set_Uniforms(Render::ShaderStage::Pixel, psUniform);
	for (const RetailShader::TextureUse &use : pixel.layout->textures)
	{
		if (use.slot >= call.textures.size() || !call.textures[use.slot].texture || !call.textures[use.slot].sampler)
		{
			Safe_Error(error, "missing terrain fixed texture binding");
			return false;
		}
		if (!Layer.Set_Textures(Render::ShaderStage::Pixel, use.slot, &call.textures[use.slot], 1))
		{
			Safe_Error(error, "terrain fixed texture binding rejected");
			return false;
		}
	}
	Render::DrawIndexedArguments args;
	args.indexCount = call.indexCount;
	args.firstIndex = call.firstIndex;
	args.baseVertex = call.baseVertex;
	Layer.Draw_Indexed(args);
	return true;
}

bool W3DLayerTerrainDraw::Draw_Atlas_Sample(Render::TextureId atlas, const Render::SamplerDesc &samplerDesc,
	float minU, float minV, float maxU, float maxV, std::string *error)
{
	if (!Active || !atlas)
	{
		Safe_Error(error, "atlas sample inactive or missing texture");
		return false;
	}
	const Render::SamplerId sampler = Layer.Create_Sampler(samplerDesc);
	if (!sampler)
	{
		Safe_Error(error, "failed to create atlas sampler");
		return false;
	}

	const AtlasSampleVertex quad[4] = {
		{-1.0f, 1.0f, 0.5f, 0xffffffffu, minU, minV},
		{1.0f, 1.0f, 0.5f, 0xffffffffu, maxU, minV},
		{1.0f, -1.0f, 0.5f, 0xffffffffu, maxU, maxV},
		{-1.0f, -1.0f, 0.5f, 0xffffffffu, minU, maxV}
	};
	const std::uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
	const Render::TransientAllocation vb = Layer.Allocate_Transient(Render::BufferUsage::Vertex, sizeof(quad));
	const Render::TransientAllocation ib = Layer.Allocate_Transient(Render::BufferUsage::Index, sizeof(indices));
	if (!vb || !ib)
	{
		Safe_Error(error, "failed to allocate atlas sample quad");
		return false;
	}
	std::memcpy(vb.cpu, quad, sizeof(quad));
	std::memcpy(ib.cpu, indices, sizeof(indices));

	W3DLayerFixedTerrainCall call;
	call.fvf = FvfXyzDUv1;
	call.vertexBuffer = vb.buffer;
	call.vertexOffset = vb.offset;
	call.indexBuffer = ib.buffer;
	call.indexOffset = ib.offset;
	call.indexCount = 6;
	Set_Identity(call.fixed.world);
	Set_Identity(call.fixed.view);
	Set_Identity(call.fixed.projection);
	for (unsigned stage = 0; stage < RetailShader::fixedStageCount; ++stage)
		Set_Identity(call.fixed.texture[stage]);
	call.fixed.render[RenderStateClipping] = 1u;
	call.fixed.render[RenderStateLighting] = 0u;
	call.fixed.render[RenderStateColorVertex] = 1u;
	call.fixed.render[RenderStateDiffuseSource] = 1u;
	call.fixed.stage[0][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::SelectArg1);
	call.fixed.stage[0][StageColorArg1] = RetailShader::StageArgument::Texture;
	call.fixed.stage[0][StageColorArg2] = RetailShader::StageArgument::Diffuse;
	call.fixed.stage[0][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::SelectArg1);
	call.fixed.stage[0][StageAlphaArg1] = RetailShader::StageArgument::Texture;
	call.fixed.stage[0][StageAlphaArg2] = RetailShader::StageArgument::Diffuse;
	call.fixed.stage[0][StageTexcoordIndex] = 0u;
	call.fixed.stage[1][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	call.fixed.stage[1][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	call.textures[0] = {atlas, sampler};
	call.blend.enabled = false;
	call.blend.writeMask = Render::ColorWriteAll;
	call.depthStencil.depthTest = false;
	call.depthStencil.depthWrite = false;
	call.raster.cull = Render::CullMode::None;
	call.label = "terrain atlas sample";

	if (!Draw_Fixed(call, error))
		return false;
	++FrameCounts.atlasSampleDraws;
	return true;
}

bool W3DLayerTerrainDraw::Draw_Shadow_Receiver(const W3DLayerTerrainShadowCall &call, std::string *error)
{
	if (!Active || call.tiles.empty() || !call.indices || !call.texture || call.indexCount == 0)
		return false;

	std::string localError;
	const auto vertex = Cache.Fixed_Vertex(RetailShadowLayer::Terrain_Shadow_Receive_Vertex_Key(), localError);
	if (!vertex)
	{
		Safe_Error(error, localError);
		return false;
	}
	if (!ShadowReceivePixel)
	{
		RetailShader::Options options;
		options.spirvWriter = RetailShader::SpirvWriter::Own;
		auto pixel = RetailShader::handWrittenShader(RetailShader::terrainShadowReceiveHash, localError, options);
		if (!pixel)
		{
			Safe_Error(error, localError);
			return false;
		}
		ShadowReceivePixel = Cache.Shader(Render::ShaderStage::Pixel, RetailShader::terrainShadowReceiveHash,
			*pixel, "terrain-shadow", &localError);
		if (!ShadowReceivePixel)
		{
			Safe_Error(error, localError);
			return false;
		}
		ShadowReceivePixelInterface = std::move(pixel->shaderInterface);
	}

	auto desc = RetailShadowLayer::Terrain_Shadow_Receive_Pipeline(Targets);
	desc.vertexShader = vertex.id;
	desc.pixelShader = ShadowReceivePixel;
	desc.vertexLayout = Cache.Fvf_Layout(RetailShadowLayer::TerrainShadowReceiveFvf);
	desc.raster.cull = call.cull;
	const auto pipeline = Cache.Pipeline(desc, &localError);
	if (!pipeline)
	{
		Safe_Error(error, localError);
		return false;
	}
	const auto sampler = Layer.Create_Sampler(RetailShadowLayer::Terrain_Shadow_Receive_Sampler());
	const auto vertexUniforms = Pack_Constants(*vertex.layout, call.vertexConstants);
	const auto pixelUniforms = Pack_Constants(ShadowReceivePixelInterface, call.pixelConstants);
	if (!sampler || !vertexUniforms.buffer || !pixelUniforms.buffer)
	{
		Safe_Error(error, "could not allocate terrain shadow receiver bindings");
		return false;
	}

	const Render::TextureBinding texture{call.texture, sampler};
	const Render::TextureBinding stages[] = {texture, texture, texture, texture};
	Layer.Push_Label(desc.label);
	if (!Layer.Set_Textures(Render::ShaderStage::Pixel, 0, stages, std::size(stages)))
	{
		Layer.Pop_Label();
		Safe_Error(error, "could not bind terrain shadow receiver texture");
		return false;
	}
	Layer.Set_Pipeline(pipeline);
	Layer.Set_Viewport(CurrentViewport);
	Layer.Set_Scissor(CurrentScissor);
	Layer.Set_Depth_Bias({});
	Layer.Set_Index_Buffer(call.indices, 0, Render::IndexFormat::UInt16);
	Layer.Set_Uniforms(Render::ShaderStage::Vertex, vertexUniforms);
	Layer.Set_Uniforms(Render::ShaderStage::Pixel, pixelUniforms);
	for (const auto tile : call.tiles)
	{
		const Render::VertexBufferBinding binding{tile, 0};
		Layer.Set_Vertex_Buffers(0, &binding, 1);
		Layer.Draw_Indexed({call.indexCount});
	}
	Layer.Pop_Label();
	FrameCounts.terrainShadowDraws += call.tiles.size();
	return true;
}

bool W3DLayerTerrainDraw::Draw_Depth_Prepass(const W3DLayerTerrainDepthCall &call, std::string *error)
{
	W3DLayerFixedTerrainCall fixedCall;
	fixedCall.fvf = call.fvf;
	fixedCall.vertexBuffer = call.vertexBuffer;
	fixedCall.vertexOffset = call.vertexOffset;
	fixedCall.indexBuffer = call.indexBuffer;
	fixedCall.indexOffset = call.indexOffset;
	fixedCall.indexCount = call.indexCount;
	fixedCall.firstIndex = call.firstIndex;
	fixedCall.baseVertex = call.baseVertex;
	std::memcpy(fixedCall.fixed.world, call.world, sizeof(call.world));
	std::memcpy(fixedCall.fixed.view, call.view, sizeof(call.view));
	std::memcpy(fixedCall.fixed.projection, call.projection, sizeof(call.projection));
	for (unsigned stage = 0; stage < RetailShader::fixedStageCount; ++stage)
		Set_Identity(fixedCall.fixed.texture[stage]);
	fixedCall.fixed.render[RenderStateClipping] = 1u;
	fixedCall.fixed.render[RenderStateLighting] = 0u;
	fixedCall.fixed.stage[0][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	fixedCall.fixed.stage[0][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	fixedCall.blend.enabled = false;
	fixedCall.blend.writeMask = 0u;
	fixedCall.depthStencil.depthTest = true;
	fixedCall.depthStencil.depthWrite = true;
	fixedCall.depthStencil.depthCompare = Render::CompareFunction::LessEqual;
	fixedCall.raster.cull = call.cull;
	fixedCall.label = "terrain depth prepass";
	if (!Draw_Fixed(fixedCall, error))
		return false;
	++FrameCounts.terrainDepthDraws;
	return true;
}

bool W3DLayerTerrainDraw::Draw_Shroud_Pass(const W3DLayerTerrainShroudCall &call, std::string *error)
{
	if (!call.shroudTexture)
	{
		Safe_Error(error, "missing shroud texture");
		return false;
	}
	Render::SamplerDesc samplerDesc;
	samplerDesc.addressU = Render::AddressMode::Clamp;
	samplerDesc.addressV = Render::AddressMode::Clamp;
	samplerDesc.minFilter = call.filterLinear ? Render::Filter::Linear : Render::Filter::Nearest;
	samplerDesc.magFilter = call.filterLinear ? Render::Filter::Linear : Render::Filter::Nearest;
	samplerDesc.mipFilter = Render::MipFilter::None;
	const Render::SamplerId sampler = Layer.Create_Sampler(samplerDesc);
	if (!sampler)
	{
		Safe_Error(error, "failed to create shroud sampler");
		return false;
	}

	W3DLayerFixedTerrainCall fixedCall;
	fixedCall.fvf = call.fvf;
	fixedCall.vertexBuffer = call.vertexBuffer;
	fixedCall.vertexOffset = call.vertexOffset;
	fixedCall.indexBuffer = call.indexBuffer;
	fixedCall.indexOffset = call.indexOffset;
	fixedCall.indexCount = call.indexCount;
	fixedCall.firstIndex = call.firstIndex;
	fixedCall.baseVertex = call.baseVertex;
	std::memcpy(fixedCall.fixed.world, call.world, sizeof(call.world));
	std::memcpy(fixedCall.fixed.view, call.view, sizeof(call.view));
	std::memcpy(fixedCall.fixed.projection, call.projection, sizeof(call.projection));
	for (unsigned stage = 0; stage < RetailShader::fixedStageCount; ++stage)
		Set_Identity(fixedCall.fixed.texture[stage]);
	std::memcpy(fixedCall.fixed.texture[0], call.shroudProjection, sizeof(call.shroudProjection));
	fixedCall.fixed.render[RenderStateClipping] = 1u;
	fixedCall.fixed.render[RenderStateLighting] = 0u;
	fixedCall.fixed.stage[0][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::SelectArg1);
	fixedCall.fixed.stage[0][StageColorArg1] = RetailShader::StageArgument::Texture;
	fixedCall.fixed.stage[0][StageColorArg2] = RetailShader::StageArgument::Current;
	fixedCall.fixed.stage[0][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::SelectArg1);
	fixedCall.fixed.stage[0][StageAlphaArg1] = RetailShader::StageArgument::Texture;
	fixedCall.fixed.stage[0][StageAlphaArg2] = RetailShader::StageArgument::Current;
	fixedCall.fixed.stage[0][StageTexcoordIndex] = TexcoordCameraPosition;
	fixedCall.fixed.stage[0][StageTransformFlags] = TransformCount2;
	fixedCall.fixed.stage[1][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	fixedCall.fixed.stage[1][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	fixedCall.textures[0] = {call.shroudTexture, sampler};
	fixedCall.blend.enabled = true;
	if (call.alphaFogOfWar)
	{
		fixedCall.blend.sourceColor = Render::BlendFactor::SourceAlpha;
		fixedCall.blend.destinationColor = Render::BlendFactor::InverseSourceAlpha;
	}
	else
	{
		fixedCall.blend.sourceColor = Render::BlendFactor::DestinationColor;
		fixedCall.blend.destinationColor = Render::BlendFactor::Zero;
	}
	fixedCall.blend.colorOperation = Render::BlendOperation::Add;
	fixedCall.blend.sourceAlpha = Render::BlendFactor::Zero;
	fixedCall.blend.destinationAlpha = Render::BlendFactor::One;
	fixedCall.blend.alphaOperation = Render::BlendOperation::Add;
	fixedCall.blend.writeMask = Render::ColorWriteRed | Render::ColorWriteGreen | Render::ColorWriteBlue;
	fixedCall.depthStencil.depthTest = true;
	fixedCall.depthStencil.depthWrite = false;
	fixedCall.depthStencil.depthCompare = Render::CompareFunction::Equal;
	fixedCall.raster.cull = call.cull;
	fixedCall.label = "terrain shroud";
	if (!Draw_Fixed(fixedCall, error))
		return false;
	++FrameCounts.shroudDraws;
	return true;
}

bool W3DLayerTerrainDraw::Draw_Shore_Pass(const W3DLayerTerrainShoreCall &call, std::string *error)
{
	if (!call.destAlphaLut)
	{
		Safe_Error(error, "missing shoreline destination alpha LUT");
		return false;
	}
	Render::SamplerDesc samplerDesc;
	samplerDesc.addressU = Render::AddressMode::Clamp;
	samplerDesc.addressV = Render::AddressMode::Clamp;
	samplerDesc.minFilter = Render::Filter::Linear;
	samplerDesc.magFilter = Render::Filter::Linear;
	samplerDesc.mipFilter = Render::MipFilter::None;
	const Render::SamplerId sampler = Layer.Create_Sampler(samplerDesc);
	if (!sampler)
	{
		Safe_Error(error, "failed to create shoreline sampler");
		return false;
	}

	W3DLayerFixedTerrainCall fixedCall;
	fixedCall.fvf = call.fvf;
	fixedCall.vertexBuffer = call.vertexBuffer;
	fixedCall.vertexOffset = call.vertexOffset;
	fixedCall.indexBuffer = call.indexBuffer;
	fixedCall.indexOffset = call.indexOffset;
	fixedCall.indexCount = call.indexCount;
	fixedCall.firstIndex = call.firstIndex;
	fixedCall.baseVertex = call.baseVertex;
	std::memcpy(fixedCall.fixed.world, call.world, sizeof(call.world));
	std::memcpy(fixedCall.fixed.view, call.view, sizeof(call.view));
	std::memcpy(fixedCall.fixed.projection, call.projection, sizeof(call.projection));
	for (unsigned stage = 0; stage < RetailShader::fixedStageCount; ++stage)
		Set_Identity(fixedCall.fixed.texture[stage]);
	fixedCall.fixed.render[RenderStateClipping] = 1u;
	fixedCall.fixed.render[RenderStateLighting] = 0u;
	fixedCall.fixed.render[RenderStateColorVertex] = 1u;
	fixedCall.fixed.render[RenderStateDiffuseSource] = 1u;
	fixedCall.fixed.stage[0][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::SelectArg1);
	fixedCall.fixed.stage[0][StageColorArg1] = RetailShader::StageArgument::Texture;
	fixedCall.fixed.stage[0][StageColorArg2] = RetailShader::StageArgument::Diffuse;
	fixedCall.fixed.stage[0][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::SelectArg1);
	fixedCall.fixed.stage[0][StageAlphaArg1] = RetailShader::StageArgument::Texture;
	fixedCall.fixed.stage[0][StageAlphaArg2] = RetailShader::StageArgument::Diffuse;
	fixedCall.fixed.stage[0][StageTexcoordIndex] = 0u;
	fixedCall.fixed.stage[1][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	fixedCall.fixed.stage[1][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	fixedCall.textures[0] = {call.destAlphaLut, sampler};
	fixedCall.blend.enabled = false;
	fixedCall.blend.writeMask = Render::ColorWriteAlpha;
	fixedCall.depthStencil.depthTest = true;
	fixedCall.depthStencil.depthWrite = false;
	fixedCall.depthStencil.depthCompare = Render::CompareFunction::LessEqual;
	fixedCall.raster.cull = call.cull;
	fixedCall.label = "terrain shore";
	if (!Draw_Fixed(fixedCall, error))
		return false;
	++FrameCounts.shoreDraws;
	return true;
}

bool W3DLayerTerrainDraw::Draw_Road_Or_Blend3_Pass(const W3DLayerTerrainRoadCall &call, std::string *error)
{
	if (!call.baseTexture)
	{
		Safe_Error(error, "missing road or blend3 base texture");
		return false;
	}
	Render::SamplerDesc baseSamplerDesc;
	baseSamplerDesc.addressU = call.clampBase ? Render::AddressMode::Clamp : Render::AddressMode::Wrap;
	baseSamplerDesc.addressV = call.clampBase ? Render::AddressMode::Clamp : Render::AddressMode::Wrap;
	baseSamplerDesc.minFilter = call.isBlend3 ? Render::Filter::Nearest : Render::Filter::Linear;
	baseSamplerDesc.magFilter = call.isBlend3 ? Render::Filter::Nearest : Render::Filter::Linear;
	baseSamplerDesc.mipFilter = Render::MipFilter::None;
	const Render::SamplerId baseSampler = Layer.Create_Sampler(baseSamplerDesc);

	Render::SamplerDesc noiseSamplerDesc;
	noiseSamplerDesc.addressU = Render::AddressMode::Wrap;
	noiseSamplerDesc.addressV = Render::AddressMode::Wrap;
	noiseSamplerDesc.minFilter = Render::Filter::Linear;
	noiseSamplerDesc.magFilter = Render::Filter::Linear;
	noiseSamplerDesc.mipFilter = Render::MipFilter::None;
	const Render::SamplerId noiseSampler = Layer.Create_Sampler(noiseSamplerDesc);
	if (!baseSampler || !noiseSampler)
	{
		Safe_Error(error, "failed to create road or blend3 sampler");
		return false;
	}

	auto initCommon = [&](W3DLayerFixedTerrainCall &fixedCall) {
		fixedCall.fvf = call.fvf;
		fixedCall.vertexBuffer = call.vertexBuffer;
		fixedCall.vertexOffset = call.vertexOffset;
		fixedCall.indexBuffer = call.indexBuffer;
		fixedCall.indexOffset = call.indexOffset;
		fixedCall.indexCount = call.indexCount;
		fixedCall.firstIndex = call.firstIndex;
		fixedCall.baseVertex = call.baseVertex;
		std::memcpy(fixedCall.fixed.world, call.world, sizeof(call.world));
		std::memcpy(fixedCall.fixed.view, call.view, sizeof(call.view));
		std::memcpy(fixedCall.fixed.projection, call.projection, sizeof(call.projection));
		for (unsigned stage = 0; stage < RetailShader::fixedStageCount; ++stage)
			Set_Identity(fixedCall.fixed.texture[stage]);
		fixedCall.fixed.render[RenderStateClipping] = 1u;
		fixedCall.fixed.render[RenderStateLighting] = 0u;
		fixedCall.fixed.render[RenderStateColorVertex] = 1u;
		fixedCall.fixed.render[RenderStateDiffuseSource] = 1u;
		fixedCall.depthStencil.depthTest = true;
		fixedCall.depthStencil.depthWrite = false;
		fixedCall.depthStencil.depthCompare = Render::CompareFunction::LessEqual;
		fixedCall.raster.cull = call.cull;
	};

	W3DLayerFixedTerrainCall pass0;
	initCommon(pass0);
	pass0.fixed.stage[0][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Modulate);
	pass0.fixed.stage[0][StageColorArg1] = RetailShader::StageArgument::Texture;
	pass0.fixed.stage[0][StageColorArg2] = RetailShader::StageArgument::Diffuse;
	pass0.fixed.stage[0][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Modulate);
	pass0.fixed.stage[0][StageAlphaArg1] = RetailShader::StageArgument::Texture;
	pass0.fixed.stage[0][StageAlphaArg2] = RetailShader::StageArgument::Diffuse;
	pass0.fixed.stage[0][StageTexcoordIndex] = 0u;
	pass0.textures[0] = {call.baseTexture, baseSampler};
	if (call.noise1Texture)
	{
		std::memcpy(pass0.fixed.texture[1], call.noise1Matrix, sizeof(call.noise1Matrix));
		pass0.fixed.stage[1][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Modulate);
		pass0.fixed.stage[1][StageColorArg1] = RetailShader::StageArgument::Texture;
		pass0.fixed.stage[1][StageColorArg2] = RetailShader::StageArgument::Current;
		pass0.fixed.stage[1][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Modulate);
		pass0.fixed.stage[1][StageAlphaArg1] = RetailShader::StageArgument::Texture;
		pass0.fixed.stage[1][StageAlphaArg2] = RetailShader::StageArgument::Current;
		pass0.fixed.stage[1][StageTexcoordIndex] = TexcoordCameraPosition;
		pass0.fixed.stage[1][StageTransformFlags] = TransformCount2;
		pass0.textures[1] = {call.noise1Texture, noiseSampler};
		pass0.fixed.stage[2][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
		pass0.fixed.stage[2][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	}
	else
	{
		pass0.fixed.stage[1][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
		pass0.fixed.stage[1][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	}
	pass0.blend.enabled = true;
	pass0.blend.sourceColor = Render::BlendFactor::SourceAlpha;
	pass0.blend.destinationColor = Render::BlendFactor::InverseSourceAlpha;
	pass0.blend.colorOperation = Render::BlendOperation::Add;
	pass0.blend.sourceAlpha = Render::BlendFactor::SourceAlpha;
	pass0.blend.destinationAlpha = Render::BlendFactor::InverseSourceAlpha;
	pass0.blend.alphaOperation = Render::BlendOperation::Add;
	pass0.blend.writeMask = Render::ColorWriteRed | Render::ColorWriteGreen | Render::ColorWriteBlue;
	pass0.label = call.isBlend3 ? "terrain blend3 pass0" : "terrain road pass0";
	if (!Draw_Fixed(pass0, error))
		return false;
	if (call.isBlend3)
		++FrameCounts.blend3Draws;
	else
		++FrameCounts.roadDraws;

	if (call.noise1Texture && call.noise2Texture)
	{
		W3DLayerFixedTerrainCall pass1;
		initCommon(pass1);
		std::memcpy(pass1.fixed.texture[1], call.noise2Matrix, sizeof(call.noise2Matrix));
		pass1.fixed.stage[0][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::SelectArg2);
		pass1.fixed.stage[0][StageColorArg1] = RetailShader::StageArgument::Texture;
		pass1.fixed.stage[0][StageColorArg2] = RetailShader::StageArgument::Diffuse | RetailShader::StageArgument::AlphaReplicate;
		pass1.fixed.stage[0][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::SelectArg1);
		pass1.fixed.stage[0][StageAlphaArg1] = RetailShader::StageArgument::Texture;
		pass1.fixed.stage[0][StageAlphaArg2] = RetailShader::StageArgument::Diffuse;
		pass1.fixed.stage[0][StageTexcoordIndex] = 0u;
		pass1.textures[0] = {call.baseTexture, baseSampler};
		pass1.fixed.stage[1][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::BlendCurrentAlpha);
		pass1.fixed.stage[1][StageColorArg1] = RetailShader::StageArgument::Texture;
		pass1.fixed.stage[1][StageColorArg2] = RetailShader::StageArgument::Current;
		pass1.fixed.stage[1][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
		pass1.fixed.stage[1][StageTexcoordIndex] = TexcoordCameraPosition;
		pass1.fixed.stage[1][StageTransformFlags] = TransformCount2;
		pass1.textures[1] = {call.noise2Texture, noiseSampler};
		pass1.fixed.stage[2][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
		pass1.fixed.stage[2][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
		pass1.blend.enabled = true;
		pass1.blend.sourceColor = Render::BlendFactor::Zero;
		pass1.blend.destinationColor = Render::BlendFactor::SourceColor;
		pass1.blend.colorOperation = Render::BlendOperation::Add;
		pass1.blend.sourceAlpha = Render::BlendFactor::Zero;
		pass1.blend.destinationAlpha = Render::BlendFactor::SourceColor;
		pass1.blend.alphaOperation = Render::BlendOperation::Add;
		pass1.blend.writeMask = Render::ColorWriteRed | Render::ColorWriteGreen | Render::ColorWriteBlue;
		pass1.label = call.isBlend3 ? "terrain blend3 pass1" : "terrain road pass1";
		if (!Draw_Fixed(pass1, error))
			return false;
		if (call.isBlend3)
			++FrameCounts.blend3Draws;
		else
			++FrameCounts.roadDraws;
	}
	return true;
}

bool W3DLayerTerrainDraw::Draw_Scorch_Or_Track_Pass(const W3DLayerTerrainDecalCall &call, std::string *error)
{
	auto pipeline = RetailShadowLayer::Terrain_Scorch_Pipeline(Targets);
	Render::SamplerDesc sampler = call.sampler;
	if (call.isTrack)
	{
		pipeline.label = "terrain track";
		sampler.mipFilter = Render::MipFilter::None;
	}
	if (!Draw_Decal_Pass(call, pipeline, sampler, call.isTrack, error))
		return false;
	if (call.isTrack)
		++FrameCounts.trackDraws;
	else
		++FrameCounts.scorchDraws;
	return true;
}

void W3DLayerTerrainDraw::Prewarm_Decals(const Render::TargetFormats &formats)
{
	std::string error;
	std::uint32_t stride = 0;
	auto elements = RetailShader::fvfElements(RetailShadowLayer::DecalFvf, stride, error);
	const Render::VertexLayoutId vertexLayout = Cache.Fvf_Layout(RetailShadowLayer::DecalFvf);
	if (!elements || !vertexLayout)
		return;

	RetailShader::FixedDrawState fixed;
	fixed.elements = std::move(*elements);
	fixed.render[RenderStateClipping] = 1u;
	fixed.render[RenderStateLighting] = 0u;
	fixed.render[RenderStateColorVertex] = 1u;
	fixed.render[RenderStateDiffuseSource] = 1u;
	fixed.stage[0][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Modulate);
	fixed.stage[0][StageColorArg1] = RetailShader::StageArgument::Texture;
	fixed.stage[0][StageColorArg2] = RetailShader::StageArgument::Diffuse;
	fixed.stage[0][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Modulate);
	fixed.stage[0][StageAlphaArg1] = RetailShader::StageArgument::Texture;
	fixed.stage[0][StageAlphaArg2] = RetailShader::StageArgument::Diffuse;
	fixed.stage[0][StageTexcoordIndex] = 0u;
	fixed.stage[1][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	fixed.stage[1][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);

	const auto vertexKey = RetailShader::fixedVertexKey(fixed, true, error);
	const auto vertex = vertexKey ? Cache.Fixed_Vertex(*vertexKey, error) : W3DLayerRenderCache::FixedShader{};
	const auto pixelKey = RetailShader::fixedPixelKey(fixed, error);
	const auto pixel = pixelKey ? Cache.Fixed_Pixel(*pixelKey, error) : W3DLayerRenderCache::FixedShader{};
	if (!vertex || !pixel)
		return;

	for (const RetailShadowLayer::DecalBlend blend :
		{RetailShadowLayer::DecalBlend::Multiplicative, RetailShadowLayer::DecalBlend::Alpha,
			RetailShadowLayer::DecalBlend::Additive})
	{
		Render::PipelineDesc desc = RetailShadowLayer::Decal_Pipeline(formats, blend);
		desc.vertexShader = vertex.id;
		desc.pixelShader = pixel.id;
		desc.vertexLayout = vertexLayout;
		desc.raster.cull = Render::CullMode::Front;
		Cache.Pipeline(desc, &error);
	}
}

bool W3DLayerTerrainDraw::Draw_Projected_Decal(const W3DLayerTerrainDecalCall &call,
	RetailShadowLayer::DecalBlend blend, std::string *error)
{
	const auto pipeline = RetailShadowLayer::Decal_Pipeline(Targets, blend);
	if (!Draw_Decal_Pass(call, pipeline, call.sampler, true, error))
		return false;
	++FrameCounts.projectedDecalDraws[static_cast<std::size_t>(blend)];
	return true;
}

bool W3DLayerTerrainDraw::Draw_Decal_Pass(const W3DLayerTerrainDecalCall &call,
	const Render::PipelineDesc &pipeline, const Render::SamplerDesc &samplerDesc, bool modulateAlpha, std::string *error)
{
	if (!call.texture)
	{
		Safe_Error(error, "missing decal texture");
		return false;
	}
	const Render::SamplerId sampler = Layer.Create_Sampler(samplerDesc);
	if (!sampler)
	{
		Safe_Error(error, "failed to create decal sampler");
		return false;
	}

	W3DLayerFixedTerrainCall fixedCall;
	fixedCall.fvf = call.fvf;
	fixedCall.vertexBuffer = call.vertexBuffer;
	fixedCall.vertexOffset = call.vertexOffset;
	fixedCall.indexBuffer = call.indexBuffer;
	fixedCall.indexOffset = call.indexOffset;
	fixedCall.indexCount = call.indexCount;
	fixedCall.firstIndex = call.firstIndex;
	fixedCall.baseVertex = call.baseVertex;
	std::memcpy(fixedCall.fixed.world, call.world, sizeof(call.world));
	std::memcpy(fixedCall.fixed.view, call.view, sizeof(call.view));
	std::memcpy(fixedCall.fixed.projection, call.projection, sizeof(call.projection));
	for (unsigned stage = 0; stage < RetailShader::fixedStageCount; ++stage)
		Set_Identity(fixedCall.fixed.texture[stage]);
	fixedCall.fixed.render[RenderStateClipping] = 1u;
	fixedCall.fixed.render[RenderStateLighting] = 0u;
	fixedCall.fixed.render[RenderStateColorVertex] = 1u;
	fixedCall.fixed.render[RenderStateDiffuseSource] = 1u;
	fixedCall.fixed.stage[0][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Modulate);
	fixedCall.fixed.stage[0][StageColorArg1] = RetailShader::StageArgument::Texture;
	fixedCall.fixed.stage[0][StageColorArg2] = RetailShader::StageArgument::Diffuse;
	fixedCall.fixed.stage[0][StageAlphaOp] = static_cast<std::uint32_t>(
		modulateAlpha ? RetailShader::StageOperation::Modulate : RetailShader::StageOperation::SelectArg1);
	fixedCall.fixed.stage[0][StageAlphaArg1] = RetailShader::StageArgument::Texture;
	fixedCall.fixed.stage[0][StageAlphaArg2] = RetailShader::StageArgument::Diffuse;
	fixedCall.fixed.stage[0][StageTexcoordIndex] = 0u;
	fixedCall.fixed.stage[1][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	fixedCall.fixed.stage[1][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	fixedCall.textures[0] = {call.texture, sampler};
	fixedCall.blend = pipeline.blend[0];
	fixedCall.depthStencil = pipeline.depthStencil;
	fixedCall.raster = pipeline.raster;
	fixedCall.raster.cull = call.cull;
	fixedCall.label = pipeline.label;
	return Draw_Fixed(fixedCall, error);
}
