#pragma once

#include <kumihimo/input/event.hpp>
#include <windows.h>
#include <exception>
#include <functional>
#include <string>
#include <vector>

namespace kumiusd::win32 {

// One top-level window. Normalizes OS input to Kumihimo events in logical units. Keys arrive as KeyDown, and what they
// type as TextInput. The clipboard and an inline IME composition are not handled yet; an IME
// composes in its own window and its result arrives as TextInput.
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

    void set_title(const std::wstring& title) { SetWindowTextW(handle_, title.c_str()); }
    // Shows the pointer over the window's content as one that moves a vertical border, or as an arrow.
    void show_resizing(bool);
    HWND handle() const { return handle_; }
    float scale() const; // Physical pixels per logical unit.
    bool minimized() const { return IsIconic(handle_) != 0; }
    bool closed() const { return closed_; }
    void close() { closed_ = true; } // As the user does.

    // Called for a size change while the OS runs its own modal resize loop, during which poll() does not return.
    std::function<void()> redraw;
    // Drops the mouse and keyboard input that the OS queues, but not what is sent to the window directly. For tests,
    // which a person may otherwise disturb by working on the same desktop.
    bool ignores_user = false;

private:
    static LRESULT CALLBACK procedure(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle_message(UINT, WPARAM, LPARAM);
    kumihimo::Point logical(LPARAM) const;
    template<class Event> void push(Event event);
    void press(kumihimo::PointerButton, WPARAM, LPARAM);
    void release(kumihimo::PointerButton, WPARAM, LPARAM);
    void type(wchar_t); // One UTF-16 unit of WM_CHAR.

    HWND handle_ = nullptr;
    bool resizing_ = false; // The pointer shows it.
    bool closed_ = false, exposed_ = true, sizing_ = false;
    bool leaving_ = false;       // Windows tells when the pointer leaves the window.
    bool captured_ = false;      // Gets the pointer outside the window too, while a button is down.
    wchar_t high_surrogate_ = 0; // Waits for the other half of its character.
    std::vector<kumihimo::InputEvent> input_;
    std::exception_ptr failure_; // An exception must not cross the OS's stack frames.
};

} // namespace kumiusd::win32
