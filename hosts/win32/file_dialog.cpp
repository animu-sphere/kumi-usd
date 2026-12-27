#include <win32/com.hpp>
#include <win32/file_dialog.hpp>
#include <shobjidl.h>
#include <wrl/client.h>
#include <iterator>

namespace kumiusd::win32 {

using Microsoft::WRL::ComPtr;

namespace {

std::filesystem::path result_of(IFileDialog& dialog) {
    ComPtr<IShellItem> chosen;
    check(dialog.GetResult(&chosen));
    wchar_t* name = nullptr;
    check(chosen->GetDisplayName(SIGDN_FILESYSPATH, &name));
    std::filesystem::path path(name);
    CoTaskMemFree(name);
    return path;
}

ComPtr<IShellItem> folder_at(const std::filesystem::path& directory) {
    ComPtr<IShellItem> folder;
    if (directory.empty() || FAILED(SHCreateItemFromParsingName(directory.c_str(), nullptr, IID_PPV_ARGS(&folder))))
        return nullptr;
    return folder;
}

} // namespace

std::optional<std::filesystem::path> choose_file(HWND owner, const std::wstring& kind,
                                                 const std::vector<std::string>& extensions,
                                                 const std::filesystem::path& directory) {
    const Com com; // Outlives the interfaces below.
    ComPtr<IFileOpenDialog> dialog;
    check(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)));
    std::wstring patterns;
    for (const auto& extension : extensions)
        patterns += (patterns.empty() ? L"*." : L";*.") + std::filesystem::path(extension).wstring();
    const COMDLG_FILTERSPEC types[]{{kind.c_str(), patterns.c_str()}, {L"All files", L"*.*"}};
    check(dialog->SetFileTypes(UINT(std::size(types)), types));
    FILEOPENDIALOGOPTIONS options{};
    check(dialog->GetOptions(&options));
    // Relative paths must keep their meaning, so the working directory stays.
    check(dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_NOCHANGEDIR));
    if (const auto folder = folder_at(directory)) check(dialog->SetFolder(folder.Get()));

    const auto shown = dialog->Show(owner);
    if (shown == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return std::nullopt;
    check(shown);
    return result_of(*dialog.Get());
}

std::optional<std::filesystem::path> choose_image_file(HWND owner, const std::filesystem::path& suggestion) {
    const Com com; // Outlives the interfaces below.
    ComPtr<IFileSaveDialog> dialog;
    check(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)));
    const COMDLG_FILTERSPEC types[]{{L"PNG", L"*.png"}, {L"JPEG", L"*.jpg;*.jpeg"}};
    check(dialog->SetFileTypes(UINT(std::size(types)), types));
    check(dialog->SetDefaultExtension(L"png")); // Follows the chosen type.
    FILEOPENDIALOGOPTIONS options{};
    check(dialog->GetOptions(&options));
    check(dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_STRICTFILETYPES | FOS_NOCHANGEDIR));
    check(dialog->SetFileName(suggestion.filename().c_str()));
    if (const auto folder = folder_at(suggestion.parent_path())) check(dialog->SetDefaultFolder(folder.Get()));

    const auto shown = dialog->Show(owner);
    if (shown == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return std::nullopt;
    check(shown);
    return result_of(*dialog.Get());
}

} // namespace kumiusd::win32
