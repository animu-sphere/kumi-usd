#include <ui/agent_panel.hpp>
#include <ui/dispatch.hpp>
#include <algorithm>
#include <utility>

namespace kumiusd::ui {

namespace authoring = kumihimo::authoring;
using workbench::Kind;
using workbench::Permission;
using workbench::Permissions;

namespace {

constexpr std::array kinds{Kind::view_state, Kind::edit, Kind::external_access};
constexpr std::array<const char*, 3> keys{"refuse", "ask", "allow"}; // In the order of Permission.
std::string key_of(Permission permission) { return keys.at(std::size_t(permission)); }

const char* describe(Kind kind) {
    switch (kind) {
        case Kind::view_state:
            return "which changes the view or the selection";
        case Kind::edit:
            return "which edits the stage, but no file";
        default:
            return "which reads files";
    }
}

} // namespace

AgentPanel::AgentPanel(authoring::Runtime& runtime, authoring::LoadedView view, Decide decide)
    : runtime_(runtime), view_(std::move(view)), decide_(std::move(decide)),
      connectable_(runtime.state("agent_connectable", false)), reads_(runtime.state("agent_reads", false)),
      kinds_{runtime.state("agent_view_state", key_of(Permission::refuse)),
             runtime.state("agent_edit", key_of(Permission::refuse)),
             runtime.state("agent_external_access", key_of(Permission::refuse))},
      address_(runtime.state("agent-address", std::string())), asked_(runtime.state("agent-asked", std::string())),
      arguments_(runtime.state("agent-arguments", std::string())),
      others_(runtime.state("agent-others", std::string())) {
    view_.bind("connectable", connectable_);
    view_.bind("reads", reads_);
    view_.bind("view_state", kinds_[0]);
    view_.bind("edit", kinds_[1]);
    view_.bind("external_access", kinds_[2]);
    view_.value("address", address_).value("asked", asked_).value("arguments", arguments_).value("others", others_);
    const auto command = [&](const char* id, const char* label, bool approved) {
        view_.command(id, take(runtime_.command(authoring::Command(id, label).run([this, approved](authoring::Change&) {
                          const bool too_soon = std::chrono::steady_clock::now() - appeared_ < reading_time;
                          if (request_ && !(approved && too_soon)) decide_(request_, approved);
                      }))));
    };
    command("agent.approve", "Approve", true);
    command("agent.refuse", "Refuse", false);
}

authoring::Element AgentPanel::compose() const { return take(view_.compose()); }

Permissions AgentPanel::read() const {
    Permissions result{.read = reads_.read()};
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        const auto found = std::ranges::find(keys, kinds_[i].read());
        if (found != keys.end()) result.of(kinds[i]) = Permission(found - keys.begin());
    }
    return result;
}

std::optional<Permissions> AgentPanel::chosen() const {
    const auto now = read();
    return now == shown_ ? std::nullopt : std::optional(now);
}

bool AgentPanel::show(const std::string& name, const Permissions& permissions, const std::optional<Request>& request) {
    const auto address = "Agents at \"" + name + "\" may:";
    std::string asked, arguments, others;
    if (request) {
        asked = "An agent asks to run " + request->command + ", " + describe(request->kind) + ", with:";
        arguments = request->arguments;
        if (request->others) others = std::to_string(request->others) + " more after this one";
    }
    const auto id = request ? request->id : 0;
    if (id != request_) appeared_ = std::chrono::steady_clock::now();
    const bool same = id == request_ && connectable_.read() == !name.empty() && address_.read() == address &&
                      read() == permissions && others_.read() == others;
    request_ = id;
    shown_ = permissions;
    if (same) return false;
    auto of = permissions;
    take(runtime_.update([&](authoring::Change& change) {
        change.set(connectable_, !name.empty());
        change.set(address_, address);
        change.set(reads_, of.read);
        for (std::size_t i = 0; i < kinds.size(); ++i) change.set(kinds_[i], key_of(of.of(kinds[i])));
        change.set(asked_, asked);
        change.set(arguments_, arguments);
        change.set(others_, others);
    }));
    return true;
}

} // namespace kumiusd::ui
