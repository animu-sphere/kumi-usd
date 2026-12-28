#pragma once

#include <workbench/renderer.hpp>
#include <algorithm>

// A renderer that draws nothing, to test what controls one.
struct FakeRenderer : kumiusd::workbench::Renderer {
    std::vector<kumiusd::workbench::RendererSetting> all{
        {pxr::TfToken("flag"), "A flag", false, false},
        {pxr::TfToken("whole"), "A whole number", 16, 16},
        {pxr::TfToken("real"), "A real number", 0.1f, 0.1f},
        {pxr::TfToken("text"), "A text", std::string("none"), std::string("none")},
    };
    bool background = true; // It draws there.
    bool obeys = true;
    bool is_paused = false, is_stopped = false;

    pxr::TfTokenVector outputs() const override { return {pxr::TfToken("color"), pxr::TfToken("depth")}; }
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
