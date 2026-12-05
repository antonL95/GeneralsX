#include "W3DDevice/GameClient/W3DLayerPost.h"

#include "RetailShader/HandWritten.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace
{

const char *const TargetLabels[] = {
	"post composite",
	"post composite 1",
	"post bloom 0",
	"post bloom 1",
	"post glow 0",
	"post glow 1",
	"post glow depth"
};

const char *const PixelShaderNames[] = {
	"PostCopy",
	"BloomExtract",
	"BloomBlur4Tap",
	"BloomComposite",
	"BloomCompositeHdr",
	"ToneMapOnly",
	"PostFxaa",
	"GlowBlur4Tap"
};

const char *const PipelineLabels[] = {
	"post copy",
	"post bloom extract",
	"post bloom blur",
	"post bloom composite",
	"post bloom composite hdr",
	"post tone map",
	"post fxaa",
	"post glow blur"
};

}

W3DLayerPost::W3DLayerPost(Render::Device &device) : Layer(device) {}

W3DLayerPost::~W3DLayerPost()
{
	Release_Targets();
	Release_Shaders();
}

const char *W3DLayerPost::Test_Flag_List()
{
	static const char *const flags = std::getenv("GENERALSX_TEST_POST_FLAGS");
	return flags;
}

bool W3DLayerPost::From_Old_Scene_Enabled()
{
	static const bool enabled = std::getenv("GENERALSX_TEST_POST_FROM_OLD_SCENE") != nullptr;
	return enabled;
}

bool W3DLayerPost::Test_Flags(W3DLayerPostSettings &settings)
{
	const char *const flags = Test_Flag_List();
	if (flags == nullptr)
		return false;
	settings.bloom = std::strstr(flags, "bloom") != nullptr;
	settings.hdr = std::strstr(flags, "hdr") != nullptr;
	settings.fxaa = std::strstr(flags, "fxaa") != nullptr;
	return true;
}

int W3DLayerPost::Target_Width(Target target) const
{
	switch (target)
	{
	case Bloom0:
	case Bloom1:
		return std::max(1, Width / 4);
	case Glow0:
	case Glow1:
	case GlowDepth:
		return GlowSize;
	default:
		return Width;
	}
}

int W3DLayerPost::Target_Height(Target target) const
{
	switch (target)
	{
	case Bloom0:
	case Bloom1:
		return std::max(1, Height / 4);
	case Glow0:
	case Glow1:
	case GlowDepth:
		return GlowSize;
	default:
		return Height;
	}
}

std::uint64_t W3DLayerPost::Target_Bytes(Target target) const
{
	return static_cast<std::uint64_t>(Target_Width(target)) * static_cast<std::uint64_t>(Target_Height(target)) * 4u;
}

void W3DLayerPost::Ensure(Target target)
{
	if (Targets[target] || Target_Width(target) <= 0 || Target_Height(target) <= 0)
		return;
	Render::TextureDesc desc;
	desc.width = static_cast<std::uint32_t>(Target_Width(target));
	desc.height = static_cast<std::uint32_t>(Target_Height(target));
	desc.label = TargetLabels[target];
	if (target == GlowDepth)
	{
		desc.format = Layer.Caps().depth24Stencil8 ? Render::PixelFormat::Depth24Stencil8 : Render::PixelFormat::Depth32FloatStencil8;
		desc.usage = Render::TextureUsage::DepthTarget;
	}
	else
	{
		desc.format = Render::PixelFormat::BGRA8;
		desc.usage = Render::TextureUsage::ColorTarget | Render::TextureUsage::Sampled | Render::TextureUsage::CopySource;
	}
	Targets[target] = Layer.Create_Texture(desc);
}

void W3DLayerPost::Ensure_Targets(const W3DLayerPostSettings &settings, bool copyOnly)
{
	const bool hasComposite = settings.bloom || settings.hdr;
	const bool hasFxaa = settings.fxaa;
	const bool hasLookup = settings.lookupBlend > 0.0f && static_cast<bool>(settings.lookupVolume);
	int fullPasses = (hasLookup ? 1 : 0) + (hasComposite ? 1 : 0) + (hasFxaa ? 1 : 0);
	if (fullPasses == 0 && (copyOnly || settings.copy))
		fullPasses = 1;
	if (fullPasses >= 1 || settings.lookupBlend > 0.0f)
		Ensure(Composite);
	if (fullPasses >= 2)
		Ensure(Composite1);
	if (settings.bloom)
	{
		Ensure(Bloom0);
		Ensure(Bloom1);
	}
	if (settings.glow)
	{
		Ensure(Glow0);
		Ensure(Glow1);
		Ensure(GlowDepth);
	}
}

void W3DLayerPost::Release_Targets()
{
	for (Render::TextureId &target : Targets)
	{
		if (target)
			Layer.Release_Texture(target);
		target = {};
	}
}

void W3DLayerPost::Release_Shaders()
{
	for (Render::ShaderId &shader : PixelShaders)
	{
		if (shader)
			Layer.Release_Shader(shader);
		shader = {};
	}
	if (VertexShader)
		Layer.Release_Shader(VertexShader);
	VertexShader = {};
	for (Render::PipelineId &pipeline : Pipelines)
		pipeline = {};
	PipelinesReady = false;
}

bool W3DLayerPost::Build_Pipelines(std::string *error)
{
	if (PipelinesReady)
		return true;

	if (!LinearClamp)
	{
		Render::SamplerDesc sampler;
		sampler.addressU = Render::AddressMode::Clamp;
		sampler.addressV = Render::AddressMode::Clamp;
		sampler.addressW = Render::AddressMode::Clamp;
		sampler.minFilter = Render::Filter::Linear;
		sampler.magFilter = Render::Filter::Linear;
		sampler.mipFilter = Render::MipFilter::None;
		LinearClamp = Layer.Create_Sampler(sampler);
	}
	if (!QuadLayout)
		QuadLayout = Layer.Create_Vertex_Layout(Render::VertexLayoutDesc{});

	const RetailShader::Translation vertex = RetailShader::postQuadVertex();
	Render::ShaderDesc vertexDesc;
	vertexDesc.stage = Render::ShaderStage::Vertex;
	vertexDesc.spirv = vertex.spirv.data();
	vertexDesc.spirvWords = vertex.spirv.size();
	vertexDesc.entryPoint = vertex.entry.c_str();
	vertexDesc.floatRegisters = vertex.interface.floatConstantsUsed;
	vertexDesc.intRegisters = vertex.interface.intConstantsUsed;
	vertexDesc.boolRegisters = vertex.interface.boolConstantsUsed;
	vertexDesc.textureSlotMask = 0;
	vertexDesc.sourceHash = RetailShader::glslTextHash(vertex.text);
	vertexDesc.label = "post quad vs";
	VertexUniformBytes = Render::Uniform_Block_Bytes(vertexDesc);

	std::string localError;
	std::string *message = error ? error : &localError;
	VertexShader = Layer.Create_Shader(vertexDesc, message);
	if (!VertexShader)
	{
		Release_Shaders();
		return false;
	}

	const auto shaders = RetailShader::handWrittenShaders();
	for (int index = 0; index < ShaderCount; ++index)
	{
		const std::string_view wanted = PixelShaderNames[index];
		const auto found = std::find_if(shaders.begin(), shaders.end(),
			[wanted](const RetailShader::NamedTranslation &entry) { return entry.name == wanted; });
		if (found == shaders.end())
		{
			*message = std::string("missing post shader ") + PixelShaderNames[index];
			Release_Shaders();
			return false;
		}
		const auto words = RetailShader::handWrittenSpirv(found->translation.text);
		if (!words || words->empty())
		{
			*message = std::string("missing SPIR-V for ") + PixelShaderNames[index];
			Release_Shaders();
			return false;
		}

		Render::ShaderDesc pixelDesc;
		pixelDesc.stage = Render::ShaderStage::Pixel;
		pixelDesc.spirv = words->data();
		pixelDesc.spirvWords = words->size();
		pixelDesc.entryPoint = found->translation.entry.c_str();
		pixelDesc.floatRegisters = found->translation.interface.floatConstantsUsed;
		pixelDesc.intRegisters = found->translation.interface.intConstantsUsed;
		pixelDesc.boolRegisters = found->translation.interface.boolConstantsUsed;
		pixelDesc.textureSlotMask = RetailShader::textureSlotMask(found->translation.interface);
		pixelDesc.sourceHash = RetailShader::glslTextHash(found->translation.text);
		pixelDesc.label = PipelineLabels[index];
		PixelUniformBytes[index] = Render::Uniform_Block_Bytes(pixelDesc);

		PixelShaders[index] = Layer.Create_Shader(pixelDesc, message);
		if (!PixelShaders[index])
		{
			Release_Shaders();
			return false;
		}

		Render::PipelineDesc pipelineDesc;
		pipelineDesc.vertexShader = VertexShader;
		pipelineDesc.pixelShader = PixelShaders[index];
		pipelineDesc.vertexLayout = QuadLayout;
		pipelineDesc.raster.cull = Render::CullMode::None;
		pipelineDesc.depthStencil.depthTest = false;
		pipelineDesc.depthStencil.depthWrite = false;
		pipelineDesc.targets.colorCount = 1;
		pipelineDesc.targets.color[0] = Render::PixelFormat::BGRA8;
		pipelineDesc.label = PipelineLabels[index];

		Pipelines[index] = Layer.Create_Pipeline(pipelineDesc, message);
		if (!Pipelines[index])
		{
			Release_Shaders();
			return false;
		}
	}

	PipelinesReady = true;
	return true;
}

bool W3DLayerPost::Draw_Pass(PassShader shader, Render::TextureId destination, int width, int height,
	const Render::TextureId *sources, std::uint32_t sourceCount, const float (*tapOffsets)[2],
	const float (*pixelConstants)[4], std::uint32_t pixelConstantCount, const char *label)
{
	if (!PipelinesReady || !destination || width <= 0 || height <= 0 || sourceCount == 0 || sourceCount > 4)
		return false;

	const Render::TransientAllocation vertexUniforms = Layer.Allocate_Transient(Render::BufferUsage::Uniform, VertexUniformBytes);
	const Render::TransientAllocation pixelUniforms = Layer.Allocate_Transient(Render::BufferUsage::Uniform, PixelUniformBytes[shader]);
	if (!vertexUniforms || !pixelUniforms)
		return false;

	std::memset(vertexUniforms.cpu, 0, VertexUniformBytes);
	auto *vsFloats = static_cast<float *>(vertexUniforms.cpu);
	if (tapOffsets != nullptr)
	{
		for (std::uint32_t tap = 0; tap < RetailShader::postQuadTaps; ++tap)
		{
			vsFloats[tap * 4 + 0] = tapOffsets[tap][0];
			vsFloats[tap * 4 + 1] = tapOffsets[tap][1];
		}
	}
	vsFloats[RetailShader::postQuadShiftRegister * 4 + 0] = 1.0f / static_cast<float>(width);
	vsFloats[RetailShader::postQuadShiftRegister * 4 + 1] = 1.0f / static_cast<float>(height);

	std::memset(pixelUniforms.cpu, 0, PixelUniformBytes[shader]);
	if (pixelConstants != nullptr && pixelConstantCount > 0)
		std::memcpy(pixelUniforms.cpu, pixelConstants, pixelConstantCount * sizeof(float) * 4u);

	Render::TextureBinding bindings[4] = {};
	for (std::uint32_t slot = 0; slot < sourceCount; ++slot)
	{
		bindings[slot].texture = sources[slot];
		bindings[slot].sampler = LinearClamp;
	}

	Render::PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = destination;
	pass.color[0].load = Render::LoadAction::DontCare;
	pass.color[0].store = Render::StoreAction::Store;
	pass.label = label;

	Layer.Begin_Pass(pass);
	Layer.Set_Pipeline(Pipelines[shader]);
	Layer.Set_Viewport({0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f});
	Layer.Set_Scissor({0, 0, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)});
	Layer.Set_Uniforms(Render::ShaderStage::Vertex, {vertexUniforms.buffer, vertexUniforms.offset, VertexUniformBytes});
	Layer.Set_Uniforms(Render::ShaderStage::Pixel, {pixelUniforms.buffer, pixelUniforms.offset, PixelUniformBytes[shader]});
	Layer.Set_Textures(Render::ShaderStage::Pixel, 0, bindings, sourceCount);
	Render::DrawArguments draw;
	draw.vertexCount = 3;
	Layer.Draw(draw);
	Layer.End_Pass();
	return true;
}

Render::TextureId W3DLayerPost::Next_Composite(Render::TextureId current) const
{
	return current.value == Targets[Composite].value ? Targets[Composite1] : Targets[Composite];
}

bool W3DLayerPost::Draw_Quad_4Tap(PassShader shader, Render::TextureId destination, int width, int height,
	Render::TextureId source, float offsetU, float offsetV, const char *label)
{
	const float taps[RetailShader::postQuadTaps][2] = {
		{-1.5f * offsetU, -1.5f * offsetV},
		{-0.5f * offsetU, -0.5f * offsetV},
		{0.5f * offsetU, 0.5f * offsetV},
		{1.5f * offsetU, 1.5f * offsetV}
	};
	const Render::TextureId sources[4] = {source, source, source, source};
	return Draw_Pass(shader, destination, width, height, sources, 4, taps, nullptr, 0, label);
}

void W3DLayerPost::Resize(int width, int height, int glowSize)
{
	if (width == Width && height == Height && glowSize == GlowSize)
		return;
	Release_Targets();
	Width = width;
	Height = height;
	GlowSize = glowSize;
}

Render::TextureId W3DLayerPost::Apply(Render::TextureId scene, const W3DLayerPostSettings &settings)
{
	const bool envActive = Test_Flag_List() != nullptr || From_Old_Scene_Enabled();
	if (!settings.enabled && !envActive)
		return scene;
	if (!scene || Width <= 0 || Height <= 0)
		return scene;

	const bool doBloom = settings.bloom;
	const bool doHdr = settings.hdr;
	const bool doFxaa = settings.fxaa;
	const bool anyEffect = doBloom || doHdr || doFxaa;
	const bool doCopy = !anyEffect && (settings.copy || envActive);
	if (!anyEffect && !doCopy)
		return scene;

	Ensure_Targets(settings, doCopy);
	if (!Build_Pipelines())
		return scene;

	Render::TextureId current = scene;

	if (doBloom && Targets[Bloom0] && Targets[Bloom1])
	{
		const int bloomW = Target_Width(Bloom0);
		const int bloomH = Target_Height(Bloom0);
		if (!Draw_Pass(ShaderBloomExtract, Targets[Bloom0], bloomW, bloomH, &current, 1, nullptr, nullptr, 0,
				"post bloom extract"))
			return scene;
		if (!Draw_Quad_4Tap(ShaderBloomBlur4Tap, Targets[Bloom1], bloomW, bloomH, Targets[Bloom0],
				1.5f / static_cast<float>(bloomW), 0.0f, "post bloom blur h"))
			return scene;
		if (!Draw_Quad_4Tap(ShaderBloomBlur4Tap, Targets[Bloom0], bloomW, bloomH, Targets[Bloom1],
				0.0f, 1.5f / static_cast<float>(bloomH), "post bloom blur v"))
			return scene;
	}

	if (doBloom || doHdr)
	{
		const Render::TextureId destination = Next_Composite(current);
		if (!destination)
			return scene;
		if (doBloom && doHdr && Targets[Bloom0])
		{
			const Render::TextureId sources[2] = {current, Targets[Bloom0]};
			if (!Draw_Pass(ShaderBloomCompositeHdr, destination, Width, Height, sources, 2, nullptr, nullptr, 0,
					"post bloom composite hdr"))
				return scene;
		}
		else if (doBloom && Targets[Bloom0])
		{
			const Render::TextureId sources[2] = {current, Targets[Bloom0]};
			if (!Draw_Pass(ShaderBloomComposite, destination, Width, Height, sources, 2, nullptr, nullptr, 0,
					"post bloom composite"))
				return scene;
		}
		else
		{
			if (!Draw_Pass(ShaderToneMapOnly, destination, Width, Height, &current, 1, nullptr, nullptr, 0,
					"post tone map"))
				return scene;
		}
		current = destination;
	}

	if (doFxaa)
	{
		const Render::TextureId destination = Next_Composite(current);
		if (!destination)
			return scene;
		if (!Draw_Quad_4Tap(ShaderFxaa, destination, Width, Height, current,
				1.0f / static_cast<float>(Width), 1.0f / static_cast<float>(Height), "post fxaa"))
			return scene;
		current = destination;
	}

	if (doCopy)
	{
		const Render::TextureId destination = Next_Composite(current);
		if (!destination)
			return scene;
		if (!Draw_Pass(ShaderCopy, destination, Width, Height, &current, 1, nullptr, nullptr, 0, "post copy"))
			return scene;
		current = destination;
	}

	return current;
}

bool W3DLayerPost::Can_Draw_Into(Render::TextureId texture, int width, int height) const
{
	if (!texture)
		return false;
	for (int index = 0; index < TargetCount; ++index)
	{
		const auto target = static_cast<Target>(index);
		if (target != GlowDepth && Targets[target].value == texture.value)
			return Target_Width(target) == width && Target_Height(target) == height;
	}
	return false;
}

W3DLayerPostCounts W3DLayerPost::Counts() const
{
	W3DLayerPostCounts counts;
	counts.width = Width;
	counts.height = Height;
	counts.glowSize = GlowSize;
	for (int target = 0; target < TargetCount; ++target)
		if (Targets[target])
		{
			++counts.targets;
			counts.bytes += Target_Bytes(static_cast<Target>(target));
		}
	return counts;
}
