#pragma once

#pragma warning(push, 0)
#include <pxr/base/tf/token.h>
#pragma warning(pop)
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace kumiusd::workbench {

using SettingValue = std::variant<bool, int, float, std::string>;

// One of a renderer's own settings. The renderer chooses its key and name, and its type stays the same.
struct RendererSetting {
    pxr::TfToken key;
    std::string name;     // For people.
    SettingValue initial; // What it has before anything sets it.
    SettingValue value;
    bool operator==(const RendererSetting&) const = default;
};

// A renderer that can draw the view.
struct RendererChoice {
    pxr::TfToken id;  // Its plugin's.
    std::string name; // For people.
    bool operator==(const RendererChoice&) const = default;
};

// The renderer that draws the view, as far as commands control it. The application supplies it, because the workbench
// knows no renderer.
class Renderer {
public:
    virtual ~Renderer() = default;

    // Those that can be switched to, with the one in use. One of them can still turn out not to start.
    virtual std::vector<RendererChoice> choices() const = 0;
    virtual pxr::TfToken id() const = 0; // Of the one in use, which the rest is about.
    // Draws with another of the choices from now on, which gets the settings that it had when it was last in use, and is
    // neither paused nor stopped. If that fails, tells why, and the one in use goes on as before.
    virtual std::optional<std::string> switch_to(const pxr::TfToken& id) = 0;

    // The outputs that it can show, starting with color.
    virtual pxr::TfTokenVector outputs() const = 0;
    virtual std::vector<RendererSetting> settings() const = 0;
    // Gives a setting a value of its type. False if the renderer has another value afterwards.
    virtual bool set(const pxr::TfToken& key, const SettingValue&) = 0;

    // Whether it draws in the background, and can be told to wait or to end that. Another stage starts it anew.
    virtual bool can_pause() const = 0;
    virtual bool can_stop() const = 0;
    virtual bool paused() const = 0;
    virtual bool stopped() const = 0; // Until it starts by itself, as after a change of the view.
    // False if the renderer did not do it.
    virtual bool pause(bool) = 0;
    virtual bool stop(bool) = 0;
};

} // namespace kumiusd::workbench
