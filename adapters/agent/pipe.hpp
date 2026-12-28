#pragma once

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

// One line to an application on this computer and one line back, over a named pipe. Only processes of the same user can
// connect. Each request has a connection of its own.
namespace kumiusd::agent {

constexpr std::size_t request_limit = std::size_t(1) << 20; // Bytes of a line.
constexpr std::size_t reply_limit = std::size_t(64) << 20;

// Letters, digits, _, - and ., at most 64.
bool valid_name(const std::string&);

class PipeServer {
public:
    // Listens from now on. `wake` is called on another thread whenever a request waits. Throws std::runtime_error if the
    // name is not valid, or if another program has it.
    PipeServer(const std::string& name, std::function<void()> wake);
    ~PipeServer();
    PipeServer(const PipeServer&) = delete;
    PipeServer& operator=(const PipeServer&) = delete;

    // The request that waits, if any. Follow it with answer().
    std::optional<std::string> take();
    void answer(std::string line);

private:
    class Pipe;
    void serve();

    std::function<void()> wake_;
    std::unique_ptr<Pipe> pipe_;
    std::mutex mutex_;
    std::condition_variable answered_;
    std::optional<std::string> request_, answer_;
    bool stopped_ = false;
    std::thread thread_; // Last, so that it finds the others.
};

struct Reply {
    enum class Status {
        answered,
        not_running, // Nothing of this user listens there.
        busy,        // Others were served for too long.
        lost,        // The application went away. The request may have been carried out.
    };
    Status status = Status::not_running;
    std::string line = {}; // If answered.
};
// Waits for the answer as long as the application takes.
Reply ask(const std::string& name, const std::string& line);

} // namespace kumiusd::agent
