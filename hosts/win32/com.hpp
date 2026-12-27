#pragma once

#include <windows.h>
#include <objbase.h>
#include <iterator>
#include <stdexcept>
#include <string>

namespace kumiusd::win32 {

// Throws, with what Windows says about the failure.
inline void check(HRESULT result) {
    if (SUCCEEDED(result)) return;
    wchar_t text[512]{};
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS | FORMAT_MESSAGE_MAX_WIDTH_MASK, nullptr,
                   DWORD(result), 0, text, DWORD(std::size(text)), nullptr);
    char utf8[1536]{};
    WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, int(std::size(utf8)), nullptr, nullptr);
    throw std::runtime_error("Windows reported " + std::to_string(result) + ": " + utf8);
}

struct Com {
    Com() { check(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)); }
    ~Com() { CoUninitialize(); }
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
};

} // namespace kumiusd::win32
