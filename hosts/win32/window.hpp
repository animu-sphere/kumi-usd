#pragma once

#include <kumihimo/input/event.hpp>
#include <windows.h>
#include <exception>
#include <functional>
#include <vector>

namespace kumiusd::win32 {

// One top-level window. Normalizes OS input to Kumihimo events in logical units. IME, clipboard and text input are
// not handled yet.
class Window {
public:
    // `width` and `height` are the client area in physical pixels.
    Window(const wchar_t* title, int width, int height);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Handles queued messages, first waiting for one when `wait` is set. Rethrows what `redraw` threw.
    void poll(bool wait);
    std::vector<kumihimo::InputEvent> take_input() { return std::exchange(input_, {}); }
    // Whether the window needs a new frame because it was resized, exposed or moved to another scale.
    bool take_exposed() { return std::exchange(exposed_, false); }

    HWND handle() const { return handle_; }
    float scale() const; // Physical pixels per logical unit.
    bool minimized() const { return IsIconic(handle_) != 0; }
    bool closed() const { return closed_; }

    // Called for a size change while the OS runs its own modal resize loop, during which poll() does not return.
    std::function<void()> redraw;

private:
    static LRESULT CALLBACK procedure(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle_message(UINT, WPARAM, LPARAM);
    kumihimo::Point logical(LPARAM) const;
    template<class Event> void push(Event event);

    HWND handle_ = nullptr;
    bool closed_ = false, exposed_ = true, sizing_ = false;
    std::vector<kumihimo::InputEvent> input_;
    std::exception_ptr failure_; // An exception must not cross the OS's stack frames.
};

} // namespace kumiusd::win32
