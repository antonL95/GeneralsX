#pragma once

#include "RenderDevice.h"
#include "RenderPipelineCache.h"
#include "RetailShader/EffectState.h"
#include "RetailShader/FixedDraw.h"
#include "RetailShader/Translator.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace ShaderTrial
{

struct DeviceCounts
{
	unsigned shaders = 0;
	unsigned pipelines = 0;
	unsigned fixedKeys = 0;
	unsigned postPasses = 0;
	unsigned precisionDecorations = 0;
	unsigned failures = 0;
};

class DeviceCheck
{
public:
	bool open(std::string &error);
	void setOptions(const RetailShader::Options &options) { m_options = options; }
	bool shader(const RetailShader::Translation &translation, const std::string &label, Render::ShaderId *id = nullptr);
	void effect(const std::filesystem::path &file);
	void fixedCaptures(const std::filesystem::path &folder);
	bool missingInputDraw();
	bool integerInputDraws();
	bool builderDraw();
	std::uint32_t builderPixels() const { return m_builderPixels; }
	bool postPasses();
	bool repeatPassPipelines();
	const DeviceCounts &counts() const { return m_counts; }

private:
	void fixedDraw(const RetailShader::FixedDrawState &state, const std::vector<uint32_t> &ps, const std::string &label);
	bool inputDraw(const std::string &label, const char *vertexSource, const Render::VertexLayoutDesc &layout,
		const std::uint8_t *attribute, std::uint32_t attributeBytes, const std::uint8_t expected[4]);
	bool postCopyDraw(Render::PipelineId copy);
	bool quadPixels(const std::string &label, Render::PipelineId pipeline, const std::vector<float> &pixelUniforms,
		const std::vector<std::uint8_t> &source, std::vector<std::uint8_t> &pixels);
	Render::PipelineId quadPipeline(const std::string &label, Render::ShaderId vertex, Render::ShaderId pixel);
	bool validSpirv(const std::string &label, const std::vector<std::uint32_t> &words);
	bool readPixels(Render::TextureId target, std::uint32_t width, std::uint32_t height, std::vector<std::uint8_t> &pixels);
	void fail(const std::string &label, const std::string &stage, const std::string &message);
	bool pipeline(const RetailShader::Translation &vertex, Render::ShaderId vertexId, Render::ShaderId pixelId,
		const RetailShader::PassState &state, bool positionOnly, const std::string &label);

	static constexpr std::uint32_t quadWidth = 8;
	static constexpr std::uint32_t quadHeight = 6;
	std::unique_ptr<Render::Device> m_device;
	RetailShader::Options m_options{.spirvWriter = RetailShader::SpirvWriter::Glslang};
	std::uint32_t m_builderPixels = 0;
	std::map<std::pair<std::uint64_t, bool>, Render::ShaderId> m_shaders;
	std::set<std::pair<std::uint64_t, std::uint64_t>> m_fixedSeen;
	DeviceCounts m_counts;
	std::unique_ptr<Render::PipelineCache> m_pipelines;
	std::vector<Render::PipelineDesc> m_passPipelines;
};

}
