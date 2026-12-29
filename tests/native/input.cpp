#include "input.hpp"
#include "expect.hpp"
#include <algorithm>
#include <array>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <ui/dispatch.hpp>

namespace kumiusd::native {

using ui::take;

void resize(Application& app, VkExtent2D size) {
    RECT frame{0, 0, LONG(size.width), LONG(size.height)};
    AdjustWindowRectExForDpi(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(app.window.handle()));
    SetWindowPos(app.window.handle(), nullptr, 0, 0, frame.right - frame.left, frame.bottom - frame.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    app.window.poll(false);
}

POINT center(const Application& app, std::string_view id) {
    const auto bounds = take(app.runtime->semantic(id)).visible_bounds(app.runtime->presentation().layout);
    return {LONG((bounds.origin.x + bounds.size.width / 2) * app.window.scale()),
            LONG((bounds.origin.y + bounds.size.height / 2) * app.window.scale())};
}

void click(Application& app, std::string_view id) {
    const auto [x, y] = center(app, id);
    SendMessageW(app.window.handle(), WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
    SendMessageW(app.window.handle(), WM_LBUTTONUP, 0, MAKELPARAM(x, y));
}

void click_scene(Application& app, double u, double v, WPARAM held) {
    const auto& content = app.request.content;
    const auto at = MAKELPARAM(LONG((content.origin.x + u * content.size.width) * app.window.scale()),
                               LONG((content.origin.y + v * content.size.height) * app.window.scale()));
    std::array<BYTE, 256> keys{};
    if (held & MK_SHIFT) keys[VK_SHIFT] = 0x80;
    if (held & MK_CONTROL) keys[VK_CONTROL] = 0x80;
    SetKeyboardState(keys.data());
    SendMessageW(app.window.handle(), WM_LBUTTONDOWN, MK_LBUTTON | held, at);
    SendMessageW(app.window.handle(), WM_LBUTTONUP, held, at);
    SetKeyboardState(std::array<BYTE, 256>{}.data());
    app.dispatch_input();
    app.settle();
}

void choose(Application& app, const std::string& menu, const std::string& item) {
    click(app, menu);
    app.dispatch_input();
    expect(app.frame(), "an open menu presents");
    click(app, menu + "-menu-item-" + item);
    app.dispatch_input();
    expect(app.open_menu->read().empty() && app.view_menu->open_menu().empty(), "a chosen item closes its menu");
}

void choose(Application& app, const std::string& menu, const std::string& submenu, const std::string& item) {
    click(app, menu);
    app.dispatch_input();
    click(app, menu + "-menu-item-" + submenu);
    app.dispatch_input();
    expect(app.frame(), "an open submenu presents");
    click(app, menu + "-menu-item-" + submenu + "-menu-item-" + item);
    app.dispatch_input();
    expect(app.view_menu->open_menu().empty(), "a chosen item of a submenu closes the menu");
}

void press(Application& app, WPARAM code, std::initializer_list<int> held) {
    std::array<BYTE, 256> keys{};
    for (const int key : held) keys[key] = 0x80;
    SetKeyboardState(keys.data());
    const bool system = code == VK_F10 || keys[VK_MENU] && !keys[VK_CONTROL];
    SendMessageW(app.window.handle(), system ? WM_SYSKEYDOWN : WM_KEYDOWN, code, 1);
    SetKeyboardState(std::array<BYTE, 256>{}.data());
    app.dispatch_input();
}

std::pair<workbench::SettingValue, std::string> renderer_setting(const Application& app, const std::string& name) {
    const auto settings = app.workbench.renderer()->settings();
    const auto found = std::ranges::find(settings, name, &workbench::RendererSetting::name);
    expect(found != settings.end(), "the renderer has the setting " + name);
    return {found->value, "renderer-setting-" + std::to_string(found - settings.begin())};
}

void type_setting(Application& app, const std::string& name, const std::wstring& text) {
    click(app, renderer_setting(app, name).second);
    app.dispatch_input();
    press(app, 'A', {VK_CONTROL});
    for (const wchar_t unit : text) SendMessageW(app.window.handle(), WM_CHAR, unit, 1);
    app.dispatch_input();
}

} // namespace kumiusd::native
