#include <win32/window.hpp>
#include <windowsx.h>
#include <chrono>
#include <stdexcept>
#include <utility>

namespace kumiusd::win32 {

namespace {
constexpr kumihimo::PointerId mouse{1};
constexpr wchar_t class_name[] = L"KumiUSDWindow";

kumihimo::Modifiers modifiers() {
    const auto down = [](int key) { return GetKeyState(key) < 0; };
    return {down(VK_SHIFT), down(VK_CONTROL), down(VK_MENU), down(VK_LWIN) || down(VK_RWIN)};
}
} // namespace

Window::Window(const wchar_t* title, int width, int height) {
    WNDCLASSEXW type{sizeof(type)};
    type.lpfnWndProc = procedure;
    type.hInstance = GetModuleHandleW(nullptr);
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.lpszClassName = class_name;
    if (!RegisterClassExW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("Cannot register the window class");
    CreateWindowExW(0, class_name, title, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                    CW_USEDEFAULT, nullptr, nullptr, type.hInstance, this);
    if (!handle_) throw std::runtime_error("Cannot create the window");
    RECT frame{0, 0, width, height};
    AdjustWindowRectExForDpi(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(handle_));
    SetWindowPos(handle_, nullptr, 0, 0, frame.right - frame.left, frame.bottom - frame.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    ShowWindow(handle_, SW_SHOW);
}

Window::~Window() {
    if (handle_) DestroyWindow(handle_);
}

void Window::poll(bool wait) {
    if (wait) WaitMessage();
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (failure_) std::rethrow_exception(std::exchange(failure_, nullptr));
}

float Window::scale() const { return float(GetDpiForWindow(handle_)) / USER_DEFAULT_SCREEN_DPI; }

kumihimo::Point Window::logical(LPARAM position) const {
    return {float(GET_X_LPARAM(position)) / scale(), float(GET_Y_LPARAM(position)) / scale()};
}

template<class Event> void Window::push(Event event) {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    input_.push_back({std::chrono::duration_cast<std::chrono::microseconds>(now), std::move(event)});
}

LRESULT CALLBACK Window::procedure(HWND handle, UINT type, WPARAM w, LPARAM l) {
    if (type == WM_NCCREATE) {
        auto* window = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        window->handle_ = handle;
        SetWindowLongPtrW(handle, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(window));
    }
    auto* window = reinterpret_cast<Window*>(GetWindowLongPtrW(handle, GWLP_USERDATA));
    return window ? window->handle_message(type, w, l) : DefWindowProcW(handle, type, w, l);
}

LRESULT Window::handle_message(UINT type, WPARAM w, LPARAM l) {
    using namespace kumihimo;
    switch (type) {
        case WM_MOUSEMOVE:
            push(PointerMove{mouse, logical(l), modifiers()});
            return 0;
        case WM_LBUTTONDOWN:
            SetCapture(handle_);
            push(PointerDown{mouse, logical(l), PointerButton::primary, modifiers()});
            return 0;
        case WM_LBUTTONUP:
            push(PointerUp{mouse, logical(l), PointerButton::primary, modifiers()});
            ReleaseCapture();
            return 0;
        case WM_KILLFOCUS:
            push(PointerCancel{mouse});
            return 0;
        case WM_KEYDOWN:
            if (w == VK_TAB) {
                if (GetKeyState(VK_SHIFT) < 0)
                    push(FocusPrevious{});
                else
                    push(FocusNext{});
                return 0;
            }
            if ((w == VK_RETURN || w == VK_SPACE) && !(HIWORD(l) & KF_REPEAT)) {
                push(Activate{});
                return 0;
            }
            break;
        case WM_ENTERSIZEMOVE:
            sizing_ = true;
            return 0;
        case WM_EXITSIZEMOVE:
            sizing_ = false;
            return 0;
        case WM_SIZE:
            exposed_ = true;
            if (sizing_ && redraw && !failure_) {
                try {
                    redraw();
                } catch (...) {
                    failure_ = std::current_exception();
                }
            }
            return 0;
        case WM_DPICHANGED: {
            const auto& frame = *reinterpret_cast<const RECT*>(l);
            SetWindowPos(handle_, nullptr, frame.left, frame.top, frame.right - frame.left, frame.bottom - frame.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            exposed_ = true;
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            ValidateRect(handle_, nullptr);
            exposed_ = true;
            return 0;
        case WM_CLOSE:
            closed_ = true; // The application destroys the window after the objects that present to it.
            return 0;
        case WM_NCDESTROY:
            SetWindowLongPtrW(handle_, GWLP_USERDATA, 0);
            handle_ = nullptr;
            return 0;
    }
    return DefWindowProcW(handle_, type, w, l);
}

} // namespace kumiusd::win32
