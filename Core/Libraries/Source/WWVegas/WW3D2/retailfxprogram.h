#pragma once

#include "RetailShader/TokenHash.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace W3dFx
{
struct Material;
}

namespace RetailFX
{

using Register = std::array<float, 4>;

struct Registers
{
	std::array<Register, 256> floats{};
	std::array<int, 16> booleans{};
};

struct Binding
{
	std::string name;
	unsigned bank;
	unsigned first;
	unsigned count;
	std::vector<uint32_t> defaults;
};

struct Operand
{
	unsigned bank;
	unsigned offset;
};

struct Instruction
{
	unsigned operation;
	unsigned components;
	bool scalar;
	std::array<Operand, 3> inputs;
	Operand output;
};

struct RegisterRange
{
	unsigned first = 0;
	unsigned count = 0;
};

struct Program
{
	std::vector<uint32_t> tokens;
	RetailShader::TokenHashes hashes;
	RegisterRange floatReads;
	RegisterRange booleanReads;
	std::vector<Binding> bindings;
	std::vector<Binding> inputs;
	std::vector<double> literals;
	std::vector<Instruction> instructions;
	unsigned tempWords = 1024;
};

using SetBinding = std::function<void(const Binding &, std::span<Register>, std::span<int>)>;

std::optional<Program> readProgram(std::span<const uint8_t> bytes, bool vertex);
std::optional<Program> readStateProgram(std::span<const uint8_t> bytes);
bool fillRegisters(const Program &program, const SetBinding &setBinding, Registers &registers);

enum class ParamId : uint8_t
{
	Unbound,
	World,
	View,
	Projection,
	ViewI,
	Shroud,
	ShadowInfo,
	Fog,
	DirectionalLight,
	PointLight,
	AmbientLightColor,
	DiffuseColor,
	ColorAmbient,
	ColorDiffuse,
	ColorSpecular,
	ColorEmissive,
	Shininess,
	Opacity,
	OpacityOverride,
	HouseColorEnable,
	Cloud,
};

struct ParamPlan
{
	std::vector<ParamId> bindings;
	std::vector<ParamId> inputs;
	unsigned registerExtent = 256;
	unsigned inputExtent = 256;
};

inline void clearRegisters(Registers &registers, unsigned floatExtent)
{
	std::fill_n(registers.floats.begin(), std::min<std::size_t>(floatExtent, registers.floats.size()), Register{});
	registers.booleans.fill(0);
}

class ClearedRegisters
{
public:
	ClearedRegisters(Registers &registers, unsigned floatExtent) : m_registers(registers), m_extent(floatExtent) {}
	~ClearedRegisters() { clearRegisters(m_registers, m_extent); }
	ClearedRegisters(const ClearedRegisters &) = delete;
	ClearedRegisters &operator=(const ClearedRegisters &) = delete;

private:
	Registers &m_registers;
	unsigned m_extent;
};

struct MeshEffectParams
{
	std::array<Register, 4> world{};
	std::array<Register, 4> view{};
	std::array<Register, 4> projection{};
	std::array<Register, 4> inverseView{};
	std::array<Register, 4> worldToShadow{};
	std::array<Register, 4> fog{};
	std::array<Register, 6> directional{};
	std::array<Register, 3> point{};
	Register shroud{};
	Register ambientLight{};
	Register diffuseColor{};
	Register colorAmbient{};
	Register colorDiffuse{};
	Register colorSpecular{};
	Register colorEmissive{};
	Register cloud{};
	float shininess = 0.0f;
	float opacity = 0.0f;
	float opacityOverride = 0.0f;
	float shadowTexel = 0.0f;
	bool hasShininess = false;
	bool useShadows = false;
	const W3dFx::Material *material = nullptr;
};

ParamId paramIdFor(std::string_view name);
ParamPlan planFor(const Program &program);
void writeBinding(const Binding &binding, const MeshEffectParams &params, std::span<Register> values);
std::bitset<256> instancedRegisters(const Program &program, const ParamPlan &plan);
bool fillRegisters(const Program &program, const ParamPlan &plan, const MeshEffectParams &params, Registers &registers);

class RegisterRecipe
{
public:
	static std::optional<RegisterRecipe> Build(const Program &program, const ParamPlan &plan, const MeshEffectParams &shared);
	bool Reset(const Program &source, const ParamPlan &plan, const MeshEffectParams &shared);
	bool Update_Shared(const MeshEffectParams &shared);
	bool Pack(const MeshEffectParams &member, Registers &registers) const;
	bool PackSlots(const MeshEffectParams &member, std::span<const unsigned> slots, std::vector<float> &record) const;
	Registers Shared_Registers() const;
	const std::bitset<256> &Member_Registers() const { return memberRegisters; }
	unsigned Member_Instructions() const { return memberInstructions; }

private:
	struct BindingEntry
	{
		const Binding *binding;
		ParamId parameter;
	};
	struct InstructionEntry
	{
		const Instruction *instruction;
		std::optional<Register> shared;
	};
	struct SharedEval
	{
		const Instruction *instruction;
		std::int32_t instructionIndex;
		std::int32_t packIndex;
		std::uint8_t foldMask;
	};

	const Program *program = nullptr;
	Registers base, inputs;
	std::bitset<256> memberRegisters;
	unsigned registerExtent = 0, inputExtent = 0, dynamicInputExtent = 0, dynamicTempExtent = 0, memberInstructions = 0;
	bool readsBank4 = false;
	std::vector<BindingEntry> memberBindings, memberInputs;
	std::vector<BindingEntry> sharedBindings, sharedInputs;
	std::vector<InstructionEntry> instructions;
	std::vector<InstructionEntry> packInstructions;
	std::vector<SharedEval> sharedEvals;
	std::vector<unsigned> sharedInputRegs;
};

}
