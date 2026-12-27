#include <win32/file_dialog.hpp>
#include <shobjidl.h>
#include <wrl/client.h>
#include <iterator>
#include <stdexcept>

namespace kumiusd::win32 {

using Microsoft::WRL::ComPtr;

namespace {

void check(HRESULT result) {
    if (FAILED(result)) throw std::runtime_error("The file dialog failed with " + std::to_string(result));
}

struct Com {
    Com() { check(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)); }
    ~Com() { CoUninitialize(); }
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
};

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
    ComPtr<IShellItem> folder;
    if (!directory.empty() && SUCCEEDED(SHCreateItemFromParsingName(directory.c_str(), nullptr, IID_PPV_ARGS(&folder))))
        check(dialog->SetFolder(folder.Get()));

    const auto shown = dialog->Show(owner);
    if (shown == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return std::nullopt;
    check(shown);
    ComPtr<IShellItem> chosen;
    check(dialog->GetResult(&chosen));
    wchar_t* name = nullptr;
    check(chosen->GetDisplayName(SIGDN_FILESYSPATH, &name));
    std::filesystem::path path(name);
    CoTaskMemFree(name);
    return path;
}

} // namespace kumiusd::win32
