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

// Lets the user choose where to save an image, as .png or .jpg, and asks before it would replace a file. Suggests a name,
// and starts in its directory unless the user saved elsewhere before. Blocks as above. Empty when cancelled.
std::optional<std::filesystem::path> choose_image_file(HWND owner, const std::filesystem::path& suggestion);

} // namespace kumiusd::win32
