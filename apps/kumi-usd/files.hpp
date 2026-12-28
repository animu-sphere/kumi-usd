#pragma once

#include <filesystem>
#include <string>

namespace kumiusd {

// OpenUSD takes paths as UTF-8, whatever the system's code page.
std::string utf8(const wchar_t* text);
std::filesystem::path path_of(const std::string& utf8);

// Where the program is, with its views and shaders beside it.
std::filesystem::path executable_directory();

std::string read_file(const std::filesystem::path&);

} // namespace kumiusd
