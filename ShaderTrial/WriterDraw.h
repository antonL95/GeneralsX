#pragma once

#include "RenderDevice.h"
#include "RetailShader/Translator.h"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{

enum class Seed : uint8_t
{
	Plain,
	Edge,
	Gentle,
	Bright
};

enum class FixedState : uint8_t
{
	Seeded,
	AlphaNever,
	AlphaLess,
	AlphaEqual,
	AlphaNotEqual,
	AlphaAlways,
	FogFlat
};

const char *seedName(Seed seed);
const char *fixedStateName(FixedState state);

struct DrawDifference
{
	std::string probe;
	std::string detail;
};

struct DrawResult
{
	unsigned draws = 0;
	unsigned changedPixels = 0;
	unsigned keptPixels = 0;
	std::optional<DrawDifference> difference;
};

class WriterDraw
{
public:
	bool open(std::string &error);
	bool compare(const RetailShader::Translation &reference, const std::vector<uint32_t> &candidate, DrawResult &result,
		std::string &error);

private:
	using Probe = std::vector<uint32_t>;

	bool comparePixel(const RetailShader::Translation &reference, const std::vector<uint32_t> &candidate, DrawResult &result,
		std::string &error);
	bool compareVertex(const RetailShader::Translation &reference, const std::vector<uint32_t> &candidate, DrawResult &result,
		std::string &error);
	Render::ShaderId shader(const std::vector<uint32_t> &words, Render::ShaderStage stage,
		const RetailShader::Interface *interface, std::string &error);
	bool draw(Render::ShaderId vertex, Render::ShaderId pixel, const RetailShader::Interface &stage,
		const std::vector<uint32_t> &vertexInputs, Render::Topology topology, uint32_t vertexCount, Seed seed, Probe &out,
		std::string &error, FixedState fixedState = FixedState::Seeded);
	void bindTextures(const RetailShader::Interface &stage, Seed seed);

	std::unique_ptr<Render::Device> m_device;
	std::map<std::pair<std::vector<uint32_t>, bool>, Render::ShaderId> m_shaders;
	std::map<std::pair<RetailShader::TextureKind, Seed>, Render::TextureId> m_textures;
	std::map<Seed, Render::SamplerId> m_samplers;
};

}
