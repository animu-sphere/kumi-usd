#pragma once

#include <workbench/renderer.hpp>
#include <algorithm>
#include <utility>

// A renderer that draws nothing, to test what controls one. It can be switched to another, which has only one setting and
// no depth, and to one that never starts.
struct FakeRenderer : kumiusd::workbench::Renderer {
    std::vector<kumiusd::workbench::RendererSetting> all{
        {pxr::TfToken("flag"), "A flag", false, false},
        {pxr::TfToken("whole"), "A whole number", 16, 16},
        {pxr::TfToken("real"), "A real number", 0.1f, 0.1f},
        {pxr::TfToken("text"), "A text", std::string("none"), std::string("none")},
    };
    std::vector<kumiusd::workbench::RendererSetting> of_other{{pxr::TfToken("size"), "A size", 4, 4}};
    pxr::TfToken current{"first"};
    bool background = true; // It draws there.
    bool obeys = true;
    bool is_paused = false, is_stopped = false;

    std::vector<kumiusd::workbench::RendererChoice> choices() const override {
        return {{pxr::TfToken("first"), "The first"},
                {pxr::TfToken("second"), "The second"},
                {pxr::TfToken("broken"), "One that does not start"}};
    }
    pxr::TfToken id() const override { return current; }
    std::optional<std::string> switch_to(const pxr::TfToken& id) override {
        if (id == "broken") return "It does not start";
        std::swap(all, of_other); // There are only two that do.
        current = id;
        is_paused = is_stopped = false;
        return {};
    }
    pxr::TfTokenVector outputs() const override {
        if (current == "second") return {pxr::TfToken("color")};
        return {pxr::TfToken("color"), pxr::TfToken("depth")};
    }
    std::vector<kumiusd::workbench::RendererSetting> settings() const override { return all; }
    // Accepts every value but the text "bad".
    bool set(const pxr::TfToken& key, const kumiusd::workbench::SettingValue& value) override {
        if (value == kumiusd::workbench::SettingValue(std::string("bad"))) return false;
        std::ranges::find(all, key, &kumiusd::workbench::RendererSetting::key)->value = value;
        return true;
    }
    bool can_pause() const override { return background; }
    bool can_stop() const override { return background; }
    bool paused() const override { return is_paused; }
    bool stopped() const override { return is_stopped; }
    bool pause(bool on) override {
        if (obeys) is_paused = on;
        return obeys;
    }
    bool stop(bool on) override {
        if (obeys) is_stopped = on;
        return obeys;
    }
};
