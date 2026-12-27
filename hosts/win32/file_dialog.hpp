#pragma once

#include <windows.h>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace kumiusd::win32 {

// Lets the user choose an existing file. Shows the files with one of the extensions, which have no dots, and offers to
// show all. Starts in `directory` if that exists. Blocks, while the owner window takes no input. Empty when cancelled.
std::optional<std::filesystem::path> choose_file(HWND owner, const std::wstring& kind,
                                                 const std::vector<std::string>& extensions,
                                                 const std::filesystem::path& directory);

} // namespace kumiusd::win32
