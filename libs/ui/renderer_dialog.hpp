#pragma once

#include <workbench/workbench.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <functional>
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace kumiusd::ui {

// All settings of the renderer, to edit and then apply together, as usdview's dialog does. Submits only those that a
// person changed. Closes when another renderer comes into use.
class RendererDialog {
public:
    using Submit = std::function<void(workbench::Command)>;

    // Construct it before the runtime mounts, with the renderer that the workbench has. `submit` is called while the
    // runtime handles input. The view is apps/kumi-usd/views/renderer_dialog.kumihimo.
    RendererDialog(kumihimo::authoring::Runtime&, kumihimo::authoring::LoadedView, const workbench::Renderer&,
                   Submit submit);
    RendererDialog(const RendererDialog&) = delete;
    RendererDialog& operator=(const RendererDialog&) = delete;

    // Call while the runtime composes.
    kumihimo::authoring::Element compose() const;
    // Opens it with the renderer's current values.
    void open(kumihimo::authoring::Change&, const workbench::Workbench&);
    bool is_open() const { return open_.read(); }
    // Takes in which renderer is in use and what it has now. Call it after every command. What a person typed stays,
    // unless that setting changed. False if nothing changed that the dialog shows.
    bool show(const workbench::Workbench&);

private:
    using Edit = kumihimo::Signal<kumihimo::TextEditState>;
    struct Whole {
        kumihimo::Signal<double> value;
        Edit draft;
    };
    struct Real {
        kumihimo::Signal<float> value;
        Edit draft;
    };
    using Field = std::variant<kumihimo::Signal<bool>, Whole, Real, Edit>; // In the order of SettingValue.

    // Takes in the settings of a renderer, with fields for them.
    void take_fields(const workbench::Renderer&);
    kumihimo::authoring::Element compose_fields() const;
    void write(kumihimo::authoring::Change&, std::size_t field, const workbench::SettingValue&);
    workbench::SettingValue read(std::size_t field) const;
    void apply(kumihimo::authoring::Change&);

    kumihimo::authoring::Runtime& runtime_;
    kumihimo::authoring::LoadedView view_;
    Submit submit_;
    pxr::TfToken renderer_;                            // The one in use.
    std::vector<workbench::RendererSetting> settings_; // As it had them when they were last taken in.
    std::map<pxr::TfToken, std::vector<Field>> made_;  // For each renderer so far. The runtime keeps their states.
    std::vector<Field> fields_;                        // Those for the renderer in use.
    kumihimo::Signal<bool> open_;
};

} // namespace kumiusd::ui
