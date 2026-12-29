#include <win32/window.hpp>
#include <windowsx.h>
#include <chrono>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace kumiusd::win32 {

namespace {
constexpr kumihimo::PointerId mouse{1};
constexpr wchar_t class_name[] = L"KumiUSDWindow";

kumihimo::Modifiers modifiers() {
    const auto down = [](int key) { return GetKeyState(key) < 0; };
    return {down(VK_SHIFT), down(VK_CONTROL), down(VK_MENU), down(VK_LWIN) || down(VK_RWIN)};
}

// Of a mouse message, which says itself whether Shift and Control were held. The state of the keys can already be another
// one, for example after another window became active.
kumihimo::Modifiers mouse_modifiers(WPARAM w) {
    auto result = modifiers();
    result.shift = (w & MK_SHIFT) != 0;
    result.control = (w & MK_CONTROL) != 0;
    return result;
}

std::optional<kumihimo::Key> key(WPARAM code) {
    using kumihimo::Key;
    if (code >= 'A' && code <= 'Z') return Key(int(Key::a) + int(code - 'A'));
    if (code >= '0' && code <= '9') return Key(int(Key::digit0) + int(code - '0'));
    switch (code) {
        case VK_TAB:
            return Key::tab;
        case VK_RETURN:
            return Key::enter;
        case VK_ESCAPE:
            return Key::escape;
        case VK_SPACE:
            return Key::space;
        case VK_BACK:
            return Key::backspace;
        case VK_DELETE:
            return Key::delete_key;
        case VK_HOME:
            return Key::home;
        case VK_END:
            return Key::end;
        case VK_PRIOR:
            return Key::page_up;
        case VK_NEXT:
            return Key::page_down;
        case VK_LEFT:
            return Key::left;
        case VK_RIGHT:
            return Key::right;
        case VK_UP:
            return Key::up;
        case VK_DOWN:
            return Key::down;
        case VK_F11:
            return Key::f11;
    }
    // Named by what the key types without modifiers, whatever its place on the keyboard.
    switch (MapVirtualKeyW(UINT(code), MAPVK_VK_TO_CHAR) & 0x7fffffffu) { // The top bit marks a dead key.
        case '-':
            return Key::minus;
        case '=':
            return Key::equal;
        case '+':
            return Key::plus;
        case ',':
            return Key::comma;
        case '.':
            return Key::period;
        case '/':
            return Key::slash;
        case '\\':
            return Key::backslash;
        case ';':
            return Key::semicolon;
        case '\'':
            return Key::apostrophe;
        case '`':
            return Key::grave;
        case '[':
            return Key::left_bracket;
        case ']':
            return Key::right_bracket;
        default:
            return {};
    }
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
    const auto among = [&](UINT first, UINT last) { return message.message >= first && message.message <= last; };
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        if (ignores_user && (among(WM_KEYFIRST, WM_KEYLAST) || among(WM_MOUSEFIRST, WM_MOUSELAST) ||
                             among(WM_NCMOUSEMOVE, WM_NCXBUTTONDBLCLK)))
            continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (failure_) std::rethrow_exception(std::exchange(failure_, nullptr));
}

void Window::show_resizing(bool resizing) {
    if (resizing == std::exchange(resizing_, resizing)) return;
    SetCursor(LoadCursorW(nullptr, resizing ? IDC_SIZEWE : IDC_ARROW));
}

float Window::scale() const { return float(GetDpiForWindow(handle_)) / USER_DEFAULT_SCREEN_DPI; }

kumihimo::Point Window::logical(LPARAM position) const {
    return {float(GET_X_LPARAM(position)) / scale(), float(GET_Y_LPARAM(position)) / scale()};
}

template<class Event> void Window::push(Event event) {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    input_.push_back({std::chrono::duration_cast<std::chrono::microseconds>(now), std::move(event)});
}

void Window::press(kumihimo::PointerButton button, WPARAM held, LPARAM position) {
    SetCapture(handle_);
    captured_ = true;
    push(kumihimo::PointerDown{mouse, logical(position), button, mouse_modifiers(held)});
}

void Window::release(kumihimo::PointerButton button, WPARAM held, LPARAM position) {
    push(kumihimo::PointerUp{mouse, logical(position), button, mouse_modifiers(held)});
    if (held & (MK_LBUTTON | MK_MBUTTON | MK_RBUTTON)) return;
    captured_ = false; // Before the message that this sends.
    ReleaseCapture();
}

void Window::type(wchar_t unit) {
    std::wstring text;
    if (IS_HIGH_SURROGATE(unit)) {
        high_surrogate_ = unit;
        return;
    }
    if (const auto high = std::exchange(high_surrogate_, wchar_t(0)); IS_LOW_SURROGATE(unit)) {
        if (!high) return;
        text += high;
    }
    text += unit;
    if (unit < 0x20 || unit == 0x7f) return; // Control characters, which arrive as keys.
    std::string utf8(4, '\0');
    utf8.resize(std::size_t(WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), utf8.data(),
                                                int(utf8.size()), nullptr, nullptr)));
    push(kumihimo::TextInput{std::move(utf8)});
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
            if (!leaving_ && !ignores_user) {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, handle_, 0};
                leaving_ = TrackMouseEvent(&track) != FALSE;
            }
            push(PointerMove{mouse, logical(l), mouse_modifiers(w)});
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(l) != HTCLIENT) break;
            SetCursor(LoadCursorW(nullptr, resizing_ ? IDC_SIZEWE : IDC_ARROW));
            return TRUE;
        case WM_MOUSELEAVE:
            leaving_ = false;
            // While a button is down, the window still gets the pointer.
            if (!captured_) push(PointerCancel{mouse});
            return 0;
        case WM_LBUTTONDOWN:
            press(PointerButton::primary, w, l);
            return 0;
        case WM_MBUTTONDOWN:
            press(PointerButton::middle, w, l);
            return 0;
        case WM_RBUTTONDOWN:
            press(PointerButton::secondary, w, l);
            return 0;
        case WM_LBUTTONUP:
            release(PointerButton::primary, w, l);
            return 0;
        case WM_MBUTTONUP:
            release(PointerButton::middle, w, l);
            return 0;
        case WM_RBUTTONUP:
            release(PointerButton::secondary, w, l);
            return 0;
        case WM_CAPTURECHANGED:
            // Something else took the pointer, so the release will not arrive.
            if (std::exchange(captured_, false)) push(PointerCancel{mouse});
            return 0;
        case WM_SYSCOMMAND:
            // Releasing Alt, which is held to move the camera, would open the window's menu and take the next key.
            if ((w & 0xfff0) == SC_KEYMENU && l == 0) return 0;
            break;
        case WM_KILLFOCUS:
            push(PointerCancel{mouse});
            return 0;
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL: {
            constexpr float notch = 48;                 // Logical units, about two rows of a list.
            POINT at{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; // Unlike other mouse messages, on the screen.
            ScreenToClient(handle_, &at);
            const auto distance = float(GET_WHEEL_DELTA_WPARAM(w)) / WHEEL_DELTA * notch;
            push(Scroll{{float(at.x) / scale(), float(at.y) / scale()},
                        type == WM_MOUSEWHEEL ? Point{0, -distance} : Point{distance, 0},
                        mouse_modifiers(w)});
            return 0;
        }
        case WM_KEYDOWN:
            if (const auto pressed = key(w)) {
                push(KeyDown{*pressed, modifiers(), (HIWORD(l) & KF_REPEAT) != 0});
                return 0;
            }
            break;
        case WM_SYSKEYDOWN:
            // F10 arrives as a system key, and would open the window's menu instead of the application's. So do letters
            // and digits with Alt. Others, such as Alt+F4, are the system's.
            if (w != VK_F10 && (w < 'A' || w > 'Z') && (w < '0' || w > '9')) break;
            push(KeyDown{w == VK_F10 ? Key::f10 : *key(w), modifiers(), (HIWORD(l) & KF_REPEAT) != 0});
            return 0;
        case WM_SYSCHAR:
            // The system would beep, because its menu has no such letter. Alt+Space opens that menu.
            if (w != L' ') return 0;
            break;
        case WM_CHAR:
            this->type(wchar_t(w));
            return 0;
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
            close(); // The application destroys the window after the objects that present to it.
            return 0;
        case WM_NCDESTROY:
            SetWindowLongPtrW(handle_, GWLP_USERDATA, 0);
            handle_ = nullptr;
            return 0;
    }
    return DefWindowProcW(handle_, type, w, l);
}

} // namespace kumiusd::win32
