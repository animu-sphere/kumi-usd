#include <ui/debug_flags_dialog.hpp>
#include <ui/dispatch.hpp>
#include <workbench/value_text.hpp>
#include <algorithm>
#include <utility>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;
using workbench::DebugFlag;

namespace {

// Of the rows. A flag can have the name of its group.
const std::string group_key = "group-", flag_key = "flag-";

std::string group_of(const std::string& flag) { return flag.substr(0, flag.find('_')); }

} // namespace

DebugFlagsDialog::DebugFlagsDialog(authoring::Runtime& runtime, authoring::LoadedView view, Submit submit)
    : runtime_(runtime), view_(std::move(view)), submit_(std::move(submit)),
      open_(runtime.state("debug-flags-open", false)), items_(runtime.state("debug-flags", tree())) {
    const auto command = [&](const char* id, const char* label, std::function<void(authoring::Change&)> run) {
        view_.command(id, take(runtime.command(authoring::Command(id, label).run(std::move(run)))));
    };
    command("flags.activate", "Turn on or off, or expand or collapse",
            [this](authoring::Change& change) { activate(change); });
    command("flags.close", "Close", [this](authoring::Change& change) { change.set(open_, false); });
    command("flags.scroll", "Scroll debug flags", [](authoring::Change&) {}); // The runtime scrolls by itself.
    view_.bind("open", open_);
    view_.data("flags", authoring::Value<Tree>(items_));
    view_.bind("widths", runtime.state("debug_flags_widths", authoring::ColumnWidths{}));
    // The runtime supplies these to the view it mounts, but not to one placed in it.
    placed_.scroll_boxes([&runtime](std::string_view id) { return runtime.scroll(id); })
        .virtual_layouts([&runtime](std::string_view id) { return runtime.virtual_layout(id); });
}

authoring::Element DebugFlagsDialog::compose() const { return take(view_.compose(placed_)); }

void DebugFlagsDialog::open(authoring::Change& change) {
    // With its rows, so that the first of them takes the focus.
    flags_ = workbench::debug_flags();
    regrouped_ = false;
    change.set(items_, tree());
    change.set(open_, true);
}

DebugFlagsDialog::Tree DebugFlagsDialog::tree() const {
    std::vector<authoring::TreeTableRow> groups;
    // The flags come by name, but a longer name can stand between those of a group.
    std::vector<std::string> names;
    for (const auto& flag : flags_) names.push_back(group_of(flag.name));
    std::ranges::sort(names);
    names.erase(std::unique(names.begin(), names.end()), names.end());
    for (const auto& name : names) {
        authoring::TreeTableRow group{.key = group_key + name, .expanded = expanded_.contains(name)};
        std::size_t on = 0;
        for (const auto& flag : flags_) {
            if (group_of(flag.name) != name) continue;
            on += flag.on;
            group.children.push_back(
                {.key = flag_key + flag.name,
                 .cells = {{flag.name}, {flag.on ? "On" : "Off"}, {workbench::one_line(flag.description)}}});
        }
        group.cells = {{name}, {on ? std::to_string(on) + " on" : ""}, {""}};
        groups.push_back(std::move(group));
    }
    return authoring::share_rows(std::move(groups));
}

void DebugFlagsDialog::activate(const authoring::Change& change) {
    std::string_view key = change.control();
    for (const std::string_view prefix : {"debug-flags-item-", "debug-flags-toggle-"})
        if (key.starts_with(prefix)) key.remove_prefix(prefix.size());
    if (key.starts_with(group_key)) {
        const std::string name(key.substr(group_key.size()));
        if (!expanded_.erase(name)) expanded_.insert(name);
        regrouped_ = true;
    } else if (key.starts_with(flag_key)) {
        const auto flag = std::ranges::find(flags_, key.substr(flag_key.size()), &DebugFlag::name);
        if (flag != flags_.end()) submit_(workbench::SetDebugFlag{flag->name, !flag->on});
    }
}

bool DebugFlagsDialog::show() {
    if (!open_.read()) return false;
    auto flags = workbench::debug_flags();
    if (flags == flags_ && !regrouped_) return false;
    flags_ = std::move(flags);
    regrouped_ = false;
    take(runtime_.update([&](authoring::Change& change) { change.set(items_, tree()); }));
    return true;
}

} // namespace kumiusd::ui
