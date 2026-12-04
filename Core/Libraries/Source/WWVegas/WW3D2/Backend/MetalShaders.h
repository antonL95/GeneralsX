#pragma once

#import <Metal/Metal.h>

#include "RenderDevice.h"

#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>

namespace Render::MetalShaders
{

constexpr NSUInteger MissingAttributeBufferIndex = 24;
constexpr NSUInteger StreamBufferBase = 16;
extern const float MissingAttribute[4];

struct Shader
{
	id<MTLFunction> function = nil;
	ShaderStage stage = ShaderStage::Vertex;
};

struct Targets
{
	MTLPixelFormat color[MaxColorTargets] = {};
	MTLPixelFormat depth = MTLPixelFormatInvalid;
	MTLPixelFormat stencil = MTLPixelFormatInvalid;
};

bool makeShader(id<MTLDevice> device, const ShaderDesc &desc, Shader &shader, std::string *error);
id<MTLRenderPipelineState> makePipeline(id<MTLDevice> device, const PipelineDesc &desc, const Shader &vertex,
	const Shader *pixel, const VertexLayoutDesc &layout, const Targets &targets, std::string *error);
id<MTLDepthStencilState> makeDepthStencil(id<MTLDevice> device, const DepthStencilState &state, const Targets &targets);
MTLPrimitiveType primitiveFor(Topology topology);
MTLCullMode cullFor(CullMode cull);

class ShaderSet
{
public:
	ShaderId create(id<MTLDevice> device, const ShaderDesc &desc, std::string *error);
	void release(ShaderId shader);
	const Shader *find(ShaderId shader) const;
	std::size_t size() const { return m_shaders.size(); }

private:
	struct Entry
	{
		Shader shader;
		std::pair<std::uint64_t, ShaderStage> key;
	};

	std::unordered_map<std::uint32_t, Entry> m_shaders;
	std::map<std::pair<std::uint64_t, ShaderStage>, std::pair<id<MTLFunction>, std::uint32_t>> m_functions;
	std::uint32_t m_next = 1;
};

}
