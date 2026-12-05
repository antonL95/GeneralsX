#include "RenderPipelineList.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <system_error>
#include <tuple>

namespace Render
{
namespace
{

constexpr std::uint32_t Magic = 0x4c505847u;
constexpr std::uint64_t ChecksumSeed = 1469598103934665603ull;
constexpr std::size_t HeaderWords = 8;
constexpr std::size_t RecipeWords =
	2 * 4 * 2 + 1 + 2 + MaxVertexAttributes * 4 + MaxVertexStreams * 2 + std::tuple_size<PipelineKey>::value;
constexpr std::size_t HeaderBytes = HeaderWords * 4;
constexpr std::size_t RecipeBytes = RecipeWords * 4;
constexpr std::size_t ChecksumBytes = 8;

static_assert(HeaderBytes + PipelineRecipeLimit * RecipeBytes + ChecksumBytes <= PipelineListBytes);

std::uint64_t Checksum(const std::uint8_t *data, std::size_t size)
{
	std::uint64_t hash = ChecksumSeed;
	for (std::size_t i = 0; i < size; ++i)
	{
		hash ^= data[i];
		hash *= 1099511628211ull;
	}
	return hash;
}

class Writer
{
public:
	void Word(std::uint32_t value)
	{
		for (int shift = 0; shift < 32; shift += 8)
			Bytes.push_back(static_cast<std::uint8_t>(value >> shift));
	}

	void Wide(std::uint64_t value)
	{
		Word(static_cast<std::uint32_t>(value));
		Word(static_cast<std::uint32_t>(value >> 32));
	}

	std::vector<std::uint8_t> Bytes;
};

class Reader
{
public:
	explicit Reader(const std::vector<std::uint8_t> &bytes, std::size_t start = 0) : Bytes(bytes), Next(start) {}

	std::uint32_t Word()
	{
		std::uint32_t value = 0;
		for (int shift = 0; shift < 32; shift += 8)
			value |= static_cast<std::uint32_t>(Bytes[Next++]) << shift;
		return value;
	}

	std::uint64_t Wide()
	{
		const std::uint64_t low = Word();
		return low | static_cast<std::uint64_t>(Word()) << 32;
	}

private:
	const std::vector<std::uint8_t> &Bytes;
	std::size_t Next;
};

}

std::vector<std::uint8_t> Serialize_Pipeline_List(const std::vector<PipelineRecipe> &recipes, std::uint32_t contentVersion)
{
	const std::size_t count = std::min(recipes.size(), PipelineRecipeLimit);
	Writer out;
	out.Bytes.reserve(HeaderBytes + count * RecipeBytes + ChecksumBytes);
	out.Word(Magic);
	out.Word(PipelineListFormat);
	out.Word(contentVersion);
	out.Word(static_cast<std::uint32_t>(sizeof(PipelineDesc)));
	out.Word(static_cast<std::uint32_t>(std::tuple_size<PipelineKey>::value));
	out.Word(MaxVertexAttributes);
	out.Word(MaxVertexStreams);
	out.Word(static_cast<std::uint32_t>(count));
	for (std::size_t index = 0; index < count; ++index)
	{
		const PipelineRecipe &recipe = recipes[index];
		for (const std::uint64_t word : recipe.vertexShader)
			out.Wide(word);
		for (const std::uint64_t word : recipe.pixelShader)
			out.Wide(word);
		out.Word((recipe.hasPixelShader ? 1u : 0u) | (recipe.hasVertexLayout ? 2u : 0u));
		const VertexLayoutDesc &layout = recipe.vertexLayout;
		out.Word(layout.attributeCount);
		out.Word(layout.streamCount);
		for (const VertexAttribute &attribute : layout.attributes)
		{
			out.Word(attribute.location);
			out.Word(attribute.stream);
			out.Word(attribute.offset);
			out.Word(static_cast<std::uint32_t>(attribute.format));
		}
		for (const VertexStream &stream : layout.streams)
		{
			out.Word(stream.stride);
			out.Word(static_cast<std::uint32_t>(stream.rate));
		}
		for (const std::uint32_t word : recipe.state)
			out.Word(word);
	}
	out.Wide(Checksum(out.Bytes.data(), out.Bytes.size()));
	return out.Bytes;
}

std::optional<std::vector<PipelineRecipe>> Deserialize_Pipeline_List(const std::vector<std::uint8_t> &bytes,
	std::uint32_t contentVersion, std::string &error)
{
	if (bytes.size() < HeaderBytes + ChecksumBytes)
	{
		error = "pipeline list is too short";
		return std::nullopt;
	}
	Reader header(bytes);
	const std::uint32_t expected[] = {Magic, PipelineListFormat, contentVersion,
		static_cast<std::uint32_t>(sizeof(PipelineDesc)), static_cast<std::uint32_t>(std::tuple_size<PipelineKey>::value),
		MaxVertexAttributes, MaxVertexStreams};
	const char *names[] = {"magic", "format", "content version", "pipeline description size", "key size",
		"vertex attribute limit", "vertex stream limit"};
	for (std::size_t i = 0; i < std::size(expected); ++i)
		if (const std::uint32_t found = header.Word(); found != expected[i])
		{
			error = std::string("pipeline list ") + names[i] + " " + std::to_string(found) + " is not " + std::to_string(expected[i]);
			return std::nullopt;
		}
	const std::uint32_t count = header.Word();
	if (count > PipelineRecipeLimit)
	{
		error = "pipeline list holds " + std::to_string(count) + " recipes, over the limit";
		return std::nullopt;
	}
	if (bytes.size() != HeaderBytes + count * RecipeBytes + ChecksumBytes)
	{
		error = "pipeline list size does not match its count";
		return std::nullopt;
	}
	const std::size_t body = bytes.size() - ChecksumBytes;
	Reader trailer(bytes, body);
	if (trailer.Wide() != Checksum(bytes.data(), body))
	{
		error = "pipeline list checksum does not match";
		return std::nullopt;
	}
	Reader in(bytes, HeaderBytes);
	std::vector<PipelineRecipe> recipes(count);
	for (PipelineRecipe &recipe : recipes)
	{
		for (std::uint64_t &word : recipe.vertexShader)
			word = in.Wide();
		for (std::uint64_t &word : recipe.pixelShader)
			word = in.Wide();
		const std::uint32_t flags = in.Word();
		recipe.hasPixelShader = (flags & 1u) != 0;
		recipe.hasVertexLayout = (flags & 2u) != 0;
		VertexLayoutDesc &layout = recipe.vertexLayout;
		layout.attributeCount = in.Word();
		layout.streamCount = in.Word();
		for (VertexAttribute &attribute : layout.attributes)
		{
			attribute.location = in.Word();
			attribute.stream = in.Word();
			attribute.offset = in.Word();
			attribute.format = static_cast<AttributeFormat>(in.Word());
		}
		for (VertexStream &stream : layout.streams)
		{
			stream.stride = in.Word();
			stream.rate = static_cast<StepRate>(in.Word());
		}
		for (std::uint32_t &word : recipe.state)
			word = in.Word();
		if (flags > 3u || layout.attributeCount > MaxVertexAttributes || layout.streamCount > MaxVertexStreams)
		{
			error = "pipeline list holds a recipe out of range";
			return std::nullopt;
		}
	}
	return recipes;
}

bool Save_Pipeline_List(const std::filesystem::path &path, const std::vector<PipelineRecipe> &recipes,
	std::uint32_t contentVersion, std::string &error)
{
	const std::vector<std::uint8_t> bytes = Serialize_Pipeline_List(recipes, contentVersion);
	std::filesystem::path staged = path;
	staged += ".partial";
	{
		std::ofstream out(staged, std::ios::binary | std::ios::trunc);
		out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
		if (!out)
		{
			error = "cannot write " + staged.string();
			return false;
		}
	}
	std::error_code code;
	std::filesystem::rename(staged, path, code);
	if (code)
	{
		error = "cannot replace " + path.string() + ": " + code.message();
		std::filesystem::remove(staged, code);
		return false;
	}
	return true;
}

std::optional<std::vector<PipelineRecipe>> Load_Pipeline_List(const std::filesystem::path &path,
	std::uint32_t contentVersion, std::string &error)
{
	std::error_code code;
	const std::uintmax_t size = std::filesystem::file_size(path, code);
	if (code)
	{
		error = "no pipeline list at " + path.string();
		return std::nullopt;
	}
	if (size > PipelineListBytes)
	{
		error = "pipeline list is over " + std::to_string(PipelineListBytes) + " bytes";
		return std::nullopt;
	}
	std::ifstream in(path, std::ios::binary);
	const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
	if (bytes.size() != size)
	{
		error = "cannot read " + path.string();
		return std::nullopt;
	}
	return Deserialize_Pipeline_List(bytes, contentVersion, error);
}

}
