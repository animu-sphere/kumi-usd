#pragma once

#include <automation/agent.hpp>
#include <kumihimo/agent/request_queue.hpp>
#include <kumihimo/agent/session.hpp>
#include <kumihimo/agent_rpc/local.hpp>
#include <kumihimo/ui/runtime.hpp>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>

// Lets programs of the same user reach an automation::Agent, through Kumihimo's server.
namespace kumiusd::agent {

// Where a window listens, as Kumihimo names it. All of its applications share these names, so ours have a prefix.
std::string address(const std::string& name);
// Letters, digits, _, - and ., and not too long.
bool valid_name(const std::string&);

// Offers the operations of automation::Agent, and nothing of the UI, for as long as it lives. What still waits when it
// ends does not run. Use it from the workbench's thread, which is also the runtime's. What it borrows outlives it.
class Connection {
public:
    // `wake` is called on another thread whenever a request waits. Throws std::runtime_error if the name is not valid,
    // or if another program has it.
    Connection(kumihimo::authoring::Runtime&, automation::Agent&, const std::string& name, std::function<void()> wake);

    // Carries out what waits, and tells whether there was anything. Throws what an operation did, after answering.
    bool answer() { return queue_.drain(session_) != 0; }

private:
    kumihimo::agent::Session session_;
    kumihimo::agent::RequestQueue queue_;
    std::unique_ptr<kumihimo::agent_rpc::LocalServer> server_; // Last, because it uses the queue.
};

} // namespace kumiusd::agent
