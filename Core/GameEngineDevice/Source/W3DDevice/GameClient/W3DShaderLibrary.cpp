#include "W3DDevice/GameClient/W3DShaderLibrary.h"

#pragma push_macro("interface")
#undef interface
#include "RetailShader/ShaderLibrary.h"
#include "RetailShader/Spirv.h"
#pragma pop_macro("interface")

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

namespace W3DShaderLibrary
{
namespace
{

std::unique_ptr<RetailShader::ShaderLibrary> &Library()
{
	static std::unique_ptr<RetailShader::ShaderLibrary> library;
	return library;
}

void Configure(RetailShader::ShaderLibrary &library)
{
	library.setReport([](const std::string &message) { std::fprintf(stderr, "[ShaderCache] %s\n", message.c_str()); });
	const char *name = std::getenv("GENERALSX_SPIRV_WRITER");
	if (!name)
		return;
	if (const auto writer = RetailShader::spirvWriterNamed(name))
		library.setWriter(*writer);
	else
		std::fprintf(stderr, "[ShaderCache] GENERALSX_SPIRV_WRITER=%s is neither own nor glslang, the own writer is used\n", name);
	std::fprintf(stderr, "[ShaderCache] SPIR-V writer: %s\n",
		library.writer() == RetailShader::SpirvWriter::Own ? "own" : "glslang");
}

}

bool Open(const std::filesystem::path &userData)
{
	if (Library())
		return true;
	if (userData.empty())
	{
		std::fprintf(stderr, "[ShaderCache] no user data folder, shaders stay in memory\n");
		Library() = std::make_unique<RetailShader::ShaderLibrary>(std::filesystem::path(), RetailShader::translateToSpirv,
			RetailShader::finishWithSpirv);
		Configure(*Library());
		return false;
	}
	const std::filesystem::path folder = userData / Folder_Name;
	auto opened = RetailShader::openShaderLibrary(folder, RetailShader::translateToSpirv, RetailShader::finishWithSpirv);
	Library() = std::move(opened.library);
	Configure(*Library());
	const RetailShader::LibraryStats &stats = Library()->stats();
	if (!opened.folderReady)
		std::fprintf(stderr, "[ShaderCache] cannot create %s, shaders stay in memory\n", folder.string().c_str());
	else
		std::fprintf(stderr, "[ShaderCache] %s: %zu shaders loaded, %zu old cache files removed\n",
			(folder / RetailShader::cacheFileName()).string().c_str(), stats.loaded, opened.staleRemoved);
	if (!stats.loadError.empty())
		std::fprintf(stderr, "[ShaderCache] cache file dropped: %s\n", stats.loadError.c_str());
	return opened.folderReady;
}

RetailShader::ShaderLibrary *Get()
{
	return Library().get();
}

void Close()
{
	auto &library = Library();
	if (!library)
		return;
	const RetailShader::LibraryStats &stats = library->stats();
	std::string error;
	if (!library->save(error))
		std::fprintf(stderr, "[ShaderCache] %s\n", error.c_str());
	std::fprintf(stderr, "[ShaderCache] %zu loaded, %zu built, %zu reused, %zu failed, fallbacks=%zu\n", stats.loaded,
		stats.built, stats.hits, stats.failures, stats.fallbacks);
	library.reset();
}

}
