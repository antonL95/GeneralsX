#include "RetailShader/SpirvBuilder.h"

#include <bit>
#include <stdexcept>

namespace RetailShader::Spirv
{

namespace
{

constexpr uint32_t magic = 0x07230203;
constexpr uint32_t version10 = 0x00010000;
constexpr uint32_t addressingLogical = 0;
constexpr uint32_t memoryGlsl450 = 1;
constexpr uint32_t imageFormatUnknown = 0;

uint32_t raw(auto value)
{
	return static_cast<uint32_t>(value);
}

}

void Module::append(std::vector<uint32_t> &out, Op opcode, const std::vector<uint32_t> &operands)
{
	const uint32_t count = static_cast<uint32_t>(operands.size() + 1);
	if (count > 0xffff)
		throw std::runtime_error("spirv instruction too long");
	out.push_back(count << 16 | raw(opcode));
	out.insert(out.end(), operands.begin(), operands.end());
}

std::vector<uint32_t> Module::literalString(const std::string &text)
{
	std::vector<uint32_t> words(text.size() / 4 + 1, 0);
	for (size_t i = 0; i < text.size(); ++i)
		words[i / 4] |= static_cast<uint32_t>(static_cast<unsigned char>(text[i])) << (8 * (i % 4));
	return words;
}

Id Module::declared(Op opcode, const std::vector<uint32_t> &operands)
{
	std::vector<uint32_t> key{raw(opcode)};
	key.insert(key.end(), operands.begin(), operands.end());
	if (const auto found = m_declared.find(key); found != m_declared.end())
		return found->second;
	const Id id = newId();
	const bool typed = opcode == Op::ConstantTrue || opcode == Op::ConstantFalse || opcode == Op::Constant ||
		opcode == Op::ConstantComposite;
	std::vector<uint32_t> full;
	if (typed)
	{
		full = {operands.front(), id};
		full.insert(full.end(), operands.begin() + 1, operands.end());
	}
	else
	{
		full = {id};
		full.insert(full.end(), operands.begin(), operands.end());
	}
	append(m_globals, opcode, full);
	m_declared.emplace(std::move(key), id);
	return id;
}

Id Module::typeVoid()
{
	return declared(Op::TypeVoid, {});
}

Id Module::typeBool()
{
	return declared(Op::TypeBool, {});
}

Id Module::typeInt()
{
	return declared(Op::TypeInt, {32, 1});
}

Id Module::typeUint()
{
	return declared(Op::TypeInt, {32, 0});
}

Id Module::typeFloat()
{
	return declared(Op::TypeFloat, {32});
}

Id Module::typeVector(Id component, uint32_t count)
{
	return declared(Op::TypeVector, {component, count});
}

Id Module::typeArray(Id element, uint32_t length)
{
	return declared(Op::TypeArray, {element, constantUint(length)});
}

Id Module::typeRuntimeArray(Id element)
{
	return declared(Op::TypeRuntimeArray, {element});
}

Id Module::typeStruct(const std::vector<Id> &members)
{
	const Id id = newId();
	std::vector<uint32_t> operands{id};
	operands.insert(operands.end(), members.begin(), members.end());
	append(m_globals, Op::TypeStruct, operands);
	return id;
}

Id Module::typePointer(StorageClass storage, Id pointee)
{
	return declared(Op::TypePointer, {raw(storage), pointee});
}

Id Module::typeFunction(Id result, const std::vector<Id> &parameters)
{
	std::vector<uint32_t> operands{result};
	operands.insert(operands.end(), parameters.begin(), parameters.end());
	return declared(Op::TypeFunction, operands);
}

Id Module::typeSampledImage(Dim dim)
{
	const Id image = declared(Op::TypeImage, {typeFloat(), raw(dim), 0, 0, 0, 1, imageFormatUnknown});
	return declared(Op::TypeSampledImage, {image});
}

Id Module::constantBool(bool value)
{
	return declared(value ? Op::ConstantTrue : Op::ConstantFalse, {typeBool()});
}

Id Module::constantInt(int32_t value)
{
	return declared(Op::Constant, {typeInt(), static_cast<uint32_t>(value)});
}

Id Module::constantUint(uint32_t value)
{
	return declared(Op::Constant, {typeUint(), value});
}

Id Module::constantFloat(float value)
{
	return constantFloatBits(std::bit_cast<uint32_t>(value));
}

Id Module::constantFloatBits(uint32_t bits)
{
	return declared(Op::Constant, {typeFloat(), bits});
}

Id Module::constantComposite(Id type, const std::vector<Id> &parts)
{
	std::vector<uint32_t> operands{type};
	operands.insert(operands.end(), parts.begin(), parts.end());
	return declared(Op::ConstantComposite, operands);
}

Id Module::globalVariable(Id pointerType, StorageClass storage)
{
	if (storage == StorageClass::Function)
		throw std::runtime_error("function variables belong to a function");
	const Id id = newId();
	append(m_globals, Op::Variable, {pointerType, id, raw(storage)});
	return id;
}

Id Module::localVariable(Id pointerType)
{
	if (!m_inFunction)
		throw std::runtime_error("local variable outside a function");
	const Id id = newId();
	append(m_functionLocals, Op::Variable, {pointerType, id, raw(StorageClass::Function)});
	return id;
}

void Module::capability(Capability capability)
{
	const uint32_t value = raw(capability);
	for (size_t i = 0; i < m_capabilities.size(); i += 2)
		if (m_capabilities[i + 1] == value)
			return;
	append(m_capabilities, Op::Capability, {value});
}

void Module::entryPoint(ExecutionModel model, Id function, const std::string &name, const std::vector<Id> &interfaceIds)
{
	std::vector<uint32_t> operands{raw(model), function};
	const auto text = literalString(name);
	operands.insert(operands.end(), text.begin(), text.end());
	operands.insert(operands.end(), interfaceIds.begin(), interfaceIds.end());
	append(m_entryPoints, Op::EntryPoint, operands);
}

void Module::executionMode(Id function, ExecutionMode mode)
{
	append(m_executionModes, Op::ExecutionMode, {function, raw(mode)});
}

void Module::name(Id id, const std::string &text)
{
	std::vector<uint32_t> operands{id};
	const auto words = literalString(text);
	operands.insert(operands.end(), words.begin(), words.end());
	append(m_names, Op::Name, operands);
}

void Module::decorate(Id id, Decoration decoration, const std::vector<uint32_t> &literals)
{
	std::vector<uint32_t> operands{id, raw(decoration)};
	operands.insert(operands.end(), literals.begin(), literals.end());
	append(m_annotations, Op::Decorate, operands);
}

void Module::memberDecorate(Id structure, uint32_t member, Decoration decoration, const std::vector<uint32_t> &literals)
{
	std::vector<uint32_t> operands{structure, member, raw(decoration)};
	operands.insert(operands.end(), literals.begin(), literals.end());
	append(m_annotations, Op::MemberDecorate, operands);
}

Id Module::beginFunction(Id result, Id functionType)
{
	const Id id = newId();
	beginFunction(id, result, functionType);
	return id;
}

void Module::beginFunction(Id function, Id result, Id functionType)
{
	if (m_inFunction)
		throw std::runtime_error("function inside a function");
	m_inFunction = true;
	m_firstBlock = true;
	m_functionHead.clear();
	m_functionLocals.clear();
	m_functionBody.clear();
	append(m_functionHead, Op::Function, {result, function, 0, functionType});
}

Id Module::parameter(Id type)
{
	if (!m_inFunction || !m_firstBlock || m_blockOpen)
		throw std::runtime_error("parameter after the first block");
	const Id id = newId();
	append(m_functionHead, Op::FunctionParameter, {type, id});
	return id;
}

Id Module::label()
{
	const Id id = newId();
	label(id);
	return id;
}

void Module::label(Id id)
{
	if (!m_inFunction)
		throw std::runtime_error("label outside a function");
	if (m_blockOpen)
		throw std::runtime_error("label inside an open block");
	if (m_firstBlock)
		append(m_functionHead, Op::Label, {id});
	else
		append(m_functionBody, Op::Label, {id});
	m_firstBlock = false;
	m_blockOpen = true;
}

void Module::endFunction()
{
	if (!m_inFunction || m_blockOpen || m_firstBlock)
		throw std::runtime_error("function ends with an open or missing block");
	m_functions.insert(m_functions.end(), m_functionHead.begin(), m_functionHead.end());
	m_functions.insert(m_functions.end(), m_functionLocals.begin(), m_functionLocals.end());
	m_functions.insert(m_functions.end(), m_functionBody.begin(), m_functionBody.end());
	append(m_functions, Op::FunctionEnd, {});
	m_inFunction = false;
}

Id Module::op(Op opcode, Id resultType, const std::vector<uint32_t> &operands)
{
	if (!m_blockOpen)
		throw std::runtime_error("instruction outside a block");
	const Id id = newId();
	std::vector<uint32_t> full{resultType, id};
	full.insert(full.end(), operands.begin(), operands.end());
	append(m_functionBody, opcode, full);
	return id;
}

void Module::opVoid(Op opcode, const std::vector<uint32_t> &operands)
{
	if (!m_blockOpen)
		throw std::runtime_error("instruction outside a block");
	append(m_functionBody, opcode, operands);
	switch (opcode)
	{
		case Op::Branch: case Op::BranchConditional: case Op::Kill: case Op::Return: case Op::ReturnValue:
			m_blockOpen = false;
			break;
		default:
			break;
	}
}

Id Module::ext(Id resultType, Glsl450 instruction, const std::vector<uint32_t> &operands)
{
	if (!m_glsl450)
		m_glsl450 = newId();
	std::vector<uint32_t> full{m_glsl450, raw(instruction)};
	full.insert(full.end(), operands.begin(), operands.end());
	return op(Op::ExtInst, resultType, full);
}

void Module::selection(Id condition, Id whenTrue, Id whenFalse, Id merge)
{
	opVoid(Op::SelectionMerge, {merge, 0});
	opVoid(Op::BranchConditional, {condition, whenTrue, whenFalse});
}

void Module::loopHeader(Id merge, Id continueTarget, Id next)
{
	opVoid(Op::LoopMerge, {merge, continueTarget, 0});
	opVoid(Op::Branch, {next});
}

std::vector<uint32_t> Module::words() const
{
	if (m_inFunction)
		throw std::runtime_error("module has an unfinished function");
	std::vector<uint32_t> out{magic, version10, 0, m_bound, 0};
	out.insert(out.end(), m_capabilities.begin(), m_capabilities.end());
	if (m_glsl450)
	{
		std::vector<uint32_t> operands{m_glsl450};
		const auto text = literalString("GLSL.std.450");
		operands.insert(operands.end(), text.begin(), text.end());
		append(out, Op::ExtInstImport, operands);
	}
	append(out, Op::MemoryModel, {addressingLogical, memoryGlsl450});
	out.insert(out.end(), m_entryPoints.begin(), m_entryPoints.end());
	out.insert(out.end(), m_executionModes.begin(), m_executionModes.end());
	out.insert(out.end(), m_names.begin(), m_names.end());
	out.insert(out.end(), m_annotations.begin(), m_annotations.end());
	out.insert(out.end(), m_globals.begin(), m_globals.end());
	out.insert(out.end(), m_functions.begin(), m_functions.end());
	return out;
}

}
