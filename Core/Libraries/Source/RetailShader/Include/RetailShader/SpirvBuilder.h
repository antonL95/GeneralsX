#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace RetailShader::Spirv
{

using Id = uint32_t;

enum class Op : uint16_t
{
	Name = 5,
	MemberName = 6,
	ExtInstImport = 11,
	ExtInst = 12,
	MemoryModel = 14,
	EntryPoint = 15,
	ExecutionMode = 16,
	Capability = 17,
	TypeVoid = 19,
	TypeBool = 20,
	TypeInt = 21,
	TypeFloat = 22,
	TypeVector = 23,
	TypeImage = 25,
	TypeSampledImage = 27,
	TypeArray = 28,
	TypeRuntimeArray = 29,
	TypeStruct = 30,
	TypePointer = 32,
	TypeFunction = 33,
	ConstantTrue = 41,
	ConstantFalse = 42,
	Constant = 43,
	ConstantComposite = 44,
	Function = 54,
	FunctionParameter = 55,
	FunctionEnd = 56,
	FunctionCall = 57,
	Variable = 59,
	Load = 61,
	Store = 62,
	AccessChain = 65,
	Decorate = 71,
	MemberDecorate = 72,
	VectorShuffle = 79,
	CompositeConstruct = 80,
	CompositeExtract = 81,
	CompositeInsert = 82,
	ImageSampleImplicitLod = 87,
	ImageSampleExplicitLod = 88,
	ConvertFToU = 109,
	ConvertFToS = 110,
	ConvertSToF = 111,
	Bitcast = 124,
	SNegate = 126,
	FNegate = 127,
	IAdd = 128,
	FAdd = 129,
	ISub = 130,
	FSub = 131,
	IMul = 132,
	FMul = 133,
	FDiv = 136,
	VectorTimesScalar = 142,
	Dot = 148,
	Any = 154,
	All = 155,
	LogicalOr = 166,
	LogicalAnd = 167,
	LogicalNot = 168,
	Select = 169,
	IEqual = 170,
	INotEqual = 171,
	SGreaterThan = 173,
	SGreaterThanEqual = 175,
	SLessThan = 177,
	SLessThanEqual = 179,
	FOrdEqual = 180,
	FUnordNotEqual = 183,
	FOrdLessThan = 184,
	FOrdGreaterThan = 186,
	FOrdLessThanEqual = 188,
	FOrdGreaterThanEqual = 190,
	ShiftLeftLogical = 196,
	BitwiseAnd = 199,
	DPdx = 207,
	DPdy = 208,
	LoopMerge = 246,
	SelectionMerge = 247,
	Label = 248,
	Branch = 249,
	BranchConditional = 250,
	Kill = 252,
	Return = 253,
	ReturnValue = 254
};

enum class Capability : uint32_t
{
	Shader = 1,
	ClipDistance = 32
};

enum class ExecutionModel : uint32_t
{
	Vertex = 0,
	Fragment = 4
};

enum class ExecutionMode : uint32_t
{
	OriginUpperLeft = 7,
	DepthReplacing = 12
};

enum class StorageClass : uint32_t
{
	UniformConstant = 0,
	Input = 1,
	Uniform = 2,
	Output = 3,
	Private = 6,
	Function = 7
};

enum class Decoration : uint32_t
{
	Block = 2,
	BufferBlock = 3,
	ArrayStride = 6,
	BuiltIn = 11,
	Flat = 14,
	Invariant = 18,
	NonWritable = 24,
	Location = 30,
	Binding = 33,
	DescriptorSet = 34,
	Offset = 35
};

enum class BuiltIn : uint32_t
{
	Position = 0,
	PointSize = 1,
	ClipDistance = 3,
	CullDistance = 4,
	FragCoord = 15,
	FrontFacing = 17,
	FragDepth = 22,
	VertexIndex = 42,
	InstanceIndex = 43
};

enum class Dim : uint32_t
{
	Dim2D = 1,
	Dim3D = 2,
	Cube = 3
};

enum class ImageOperand : uint32_t
{
	Lod = 0x2,
	Grad = 0x4
};

enum class Glsl450 : uint32_t
{
	FAbs = 4,
	Floor = 8,
	Fract = 10,
	Sin = 13,
	Cos = 14,
	Pow = 26,
	Exp = 27,
	Exp2 = 29,
	Log2 = 30,
	Sqrt = 31,
	InverseSqrt = 32,
	FMin = 37,
	SMin = 39,
	FMax = 40,
	FClamp = 43,
	FMix = 46,
	Length = 66,
	Cross = 68,
	Normalize = 69,
	Reflect = 71
};

class Module
{
public:
	Id typeVoid();
	Id typeBool();
	Id typeInt();
	Id typeUint();
	Id typeFloat();
	Id typeVector(Id component, uint32_t count);
	Id typeArray(Id element, uint32_t length);
	Id typeRuntimeArray(Id element);
	Id typeStruct(const std::vector<Id> &members);
	Id typePointer(StorageClass storage, Id pointee);
	Id typeFunction(Id result, const std::vector<Id> &parameters);
	Id typeSampledImage(Dim dim);

	Id constantBool(bool value);
	Id constantInt(int32_t value);
	Id constantUint(uint32_t value);
	Id constantFloat(float value);
	Id constantFloatBits(uint32_t bits);
	Id constantComposite(Id type, const std::vector<Id> &parts);

	Id globalVariable(Id pointerType, StorageClass storage);
	Id localVariable(Id pointerType);

	void capability(Capability capability);
	void entryPoint(ExecutionModel model, Id function, const std::string &name, const std::vector<Id> &interfaceIds);
	void executionMode(Id function, ExecutionMode mode);
	void name(Id id, const std::string &text);
	void decorate(Id id, Decoration decoration, const std::vector<uint32_t> &literals = {});
	void memberDecorate(Id structure, uint32_t member, Decoration decoration, const std::vector<uint32_t> &literals = {});

	Id beginFunction(Id result, Id functionType);
	void beginFunction(Id function, Id result, Id functionType);
	Id parameter(Id type);
	Id label();
	void label(Id id);
	void endFunction();

	Id op(Op opcode, Id resultType, const std::vector<uint32_t> &operands);
	void opVoid(Op opcode, const std::vector<uint32_t> &operands = {});
	Id ext(Id resultType, Glsl450 instruction, const std::vector<uint32_t> &operands);
	void selection(Id condition, Id whenTrue, Id whenFalse, Id merge);
	void loopHeader(Id merge, Id continueTarget, Id next);

	Id newId() { return m_bound++; }
	bool blockOpen() const { return m_blockOpen; }
	std::vector<uint32_t> words() const;

private:
	static void append(std::vector<uint32_t> &out, Op opcode, const std::vector<uint32_t> &operands);
	static std::vector<uint32_t> literalString(const std::string &text);
	Id declared(Op opcode, const std::vector<uint32_t> &operands);

	Id m_bound = 1;
	Id m_glsl450 = 0;
	std::map<std::vector<uint32_t>, Id> m_declared;
	std::vector<uint32_t> m_capabilities;
	std::vector<uint32_t> m_entryPoints;
	std::vector<uint32_t> m_executionModes;
	std::vector<uint32_t> m_names;
	std::vector<uint32_t> m_annotations;
	std::vector<uint32_t> m_globals;
	std::vector<uint32_t> m_functions;
	std::vector<uint32_t> m_functionHead;
	std::vector<uint32_t> m_functionLocals;
	std::vector<uint32_t> m_functionBody;
	bool m_inFunction = false;
	bool m_blockOpen = false;
	bool m_firstBlock = false;
};

}
