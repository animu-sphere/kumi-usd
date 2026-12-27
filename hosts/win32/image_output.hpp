#pragma once

#include <win32/presenter.hpp>
#include <filesystem>

namespace kumiusd::win32 {

// Both leave out alpha, and throw when they fail.

// Writes a PNG or, if the extension is .jpg or .jpeg, a JPEG. Replaces a file that is there.
void save_image(const Capture&, const std::filesystem::path&);

// Puts the image on the clipboard, in place of what is there.
void copy_image(const Capture&, HWND owner);

} // namespace kumiusd::win32
