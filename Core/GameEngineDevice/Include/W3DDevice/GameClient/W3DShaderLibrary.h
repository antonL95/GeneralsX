#pragma once

#include <filesystem>

namespace RetailShader
{
class ShaderLibrary;
}

namespace W3DShaderLibrary
{

constexpr const char *Folder_Name = "ShaderCache";

bool Open(const std::filesystem::path &userData);
RetailShader::ShaderLibrary *Get();
void Close();

}
