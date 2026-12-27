#include <win32/com.hpp>
#include <win32/image_output.hpp>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace kumiusd::win32 {

using Microsoft::WRL::ComPtr;

namespace {

// Rows of BGR with their length rounded up to 4 bytes, as Windows wants them.
struct Bitmap {
    std::uint32_t stride;
    std::vector<std::uint8_t> bytes;
};

Bitmap bitmap(const Capture& image, bool top_first) {
    const auto [width, height] = image.extent;
    Bitmap result{(width * 3 + 3) / 4 * 4, {}};
    result.bytes.resize(std::size_t(result.stride) * height);
    for (std::uint32_t y = 0; y < height; ++y) {
        const auto* from = &image.pixels[std::size_t(y) * width * 4];
        auto* to = &result.bytes[std::size_t(top_first ? y : height - 1 - y) * result.stride];
        for (std::uint32_t x = 0; x < width; ++x, from += 4, to += 3) {
            to[0] = from[2];
            to[1] = from[1];
            to[2] = from[0];
        }
    }
    return result;
}

} // namespace

void save_image(const Capture& image, const std::filesystem::path& path) {
    auto extension = path.extension().wstring();
    std::ranges::transform(extension, extension.begin(), towlower);
    const bool jpeg = extension == L".jpg" || extension == L".jpeg";
    if (!jpeg && extension != L".png") throw std::runtime_error("An image can only be saved as .png or .jpg");

    const Com com; // Outlives the interfaces below.
    ComPtr<IWICImagingFactory> factory;
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)));
    ComPtr<IWICStream> stream;
    check(factory->CreateStream(&stream));
    check(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE));
    ComPtr<IWICBitmapEncoder> encoder;
    check(factory->CreateEncoder(jpeg ? GUID_ContainerFormatJpeg : GUID_ContainerFormatPng, nullptr, &encoder));
    check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
    ComPtr<IWICBitmapFrameEncode> frame;
    check(encoder->CreateNewFrame(&frame, nullptr));
    check(frame->Initialize(nullptr));
    check(frame->SetSize(image.extent.width, image.extent.height));
    auto format = GUID_WICPixelFormat24bppBGR;
    check(frame->SetPixelFormat(&format));
    if (format != GUID_WICPixelFormat24bppBGR) throw std::runtime_error("Windows cannot encode the image");
    auto pixels = bitmap(image, true);
    check(frame->WritePixels(image.extent.height, pixels.stride, UINT(pixels.bytes.size()), pixels.bytes.data()));
    check(frame->Commit());
    check(encoder->Commit());
}

void copy_image(const Capture& image, HWND owner) {
    const auto pixels = bitmap(image, false);
    BITMAPINFOHEADER header{sizeof(header)};
    header.biWidth = LONG(image.extent.width);
    header.biHeight = LONG(image.extent.height); // Above zero: the bottom row is first.
    header.biPlanes = 1;
    header.biBitCount = 24;
    header.biSizeImage = DWORD(pixels.bytes.size());
    const auto memory = GlobalAlloc(GMEM_MOVEABLE, sizeof(header) + pixels.bytes.size());
    if (!memory) throw std::runtime_error("There is no memory to copy the image");
    auto* bytes = static_cast<std::uint8_t*>(GlobalLock(memory));
    std::memcpy(bytes, &header, sizeof(header));
    std::memcpy(bytes + sizeof(header), pixels.bytes.data(), pixels.bytes.size());
    GlobalUnlock(memory);
    bool copied = false;
    if (OpenClipboard(owner)) {
        copied = EmptyClipboard() && SetClipboardData(CF_DIB, memory); // Which then owns the memory.
        CloseClipboard();
    }
    if (copied) return;
    GlobalFree(memory);
    throw std::runtime_error("Another program is using the clipboard");
}

} // namespace kumiusd::win32
