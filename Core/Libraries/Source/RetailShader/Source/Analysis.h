#pragma once

#include "RetailShader/Translator.h"

#include <array>
#include <bitset>
#include <map>
#include <set>

namespace RetailShader
{

struct VaryingSlot
{
	uint32_t usage;
	uint32_t index;
};

class Analysis
{
public:
	Analysis(const Shader &shader, const Options &options) : m_shader(shader), m_options(options)
	{
	}

	void collect();
	bool legacyPixel() const { return m_shader.pixel && m_shader.major == 1; }
	bool legacyTextureRegisters() const { return legacyPixel() && m_shader.minor < 4; }

	const Shader &m_shader;
	const Options &m_options;
	Interface m_interface;
	std::map<uint32_t, std::array<uint32_t, 4>> m_floatDefs;
	std::map<uint32_t, std::array<uint32_t, 4>> m_intDefs;
	std::map<uint32_t, bool> m_boolDefs;
	std::map<uint32_t, VaryingSlot> m_inputs;
	std::map<uint32_t, VaryingSlot> m_outputs;
	std::map<uint32_t, VaryingSlot> m_pixelInputs;
	std::map<uint32_t, VaryingSlot> m_varyings;
	std::map<uint32_t, TextureKind> m_samplers;
	std::set<uint32_t> m_pixelTexcoords;
	std::set<uint32_t> m_legacyCoordinates;
	std::set<uint32_t> m_textureRegisters;
	std::set<uint32_t> m_colorOutputs;
	std::set<uint32_t> m_misc;
	unsigned m_temps = 0;
	bool m_address = false;
	bool m_predicate = false;
	bool m_declaredInputs = false;
	std::bitset<floatConstantCount> m_floatReads;
	std::bitset<floatConstantCount> m_relativeBases;

private:
	void declare(const Instruction &instruction);
	void noteDestination(const Instruction &instruction);
	void noteSource(const Source &source);
	void noteLegacyTexture(const Instruction &instruction);
	void addLegacySampler(uint32_t slot);
	void noteMatrixRows(const Instruction &instruction);
	void selectInstanceRegisters();
};

}
