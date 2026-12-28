#pragma once

#include <application.hpp>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>

namespace kumiusd::native {

// These send messages to the window, as Windows does for a person's mouse and keyboard.

void resize(Application& app, VkExtent2D size);
// The center of a control, in physical pixels of the client area.
POINT center(const Application& app, std::string_view id);
void click(Application& app, std::string_view id);
// Clicks at a position in the viewport, from 0 to 1.
void click_scene(Application& app, double u, double v, WPARAM held = 0);
// Chooses an item of a menu bar with the mouse.
void choose(Application& app, const std::string& menu, const std::string& item);
// Chooses an item in a submenu of a menu bar with the mouse.
void choose(Application& app, const std::string& menu, const std::string& submenu, const std::string& item);
// Presses a key while others are held.
void press(Application& app, WPARAM code, std::initializer_list<int> held);
// The renderer's setting with this name for people, and its field in the dialog.
std::pair<workbench::SettingValue, std::string> renderer_setting(const Application& app, const std::string& name);
// Replaces the text of a field in the renderer's dialog.
void type_setting(Application& app, const std::string& name, const std::wstring& text);

} // namespace kumiusd::native
