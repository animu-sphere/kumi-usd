#include <agent/pipe.hpp>
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace kumiusd::agent {

namespace {

constexpr DWORD patience = 5000; // Milliseconds for the other side to read or write, which it has no reason to delay.

[[noreturn]] void fail(const std::string& what) {
    throw std::runtime_error("Agents cannot connect: " + what + " (system error " + std::to_string(GetLastError()) +
                             ")");
}

struct Close {
    void operator()(HANDLE handle) const { CloseHandle(handle); }
};
using Handle = std::unique_ptr<void, Close>;
Handle own(HANDLE handle) { return Handle(handle == INVALID_HANDLE_VALUE ? nullptr : handle); }

struct Free {
    void operator()(void* memory) const { LocalFree(memory); }
};
template<class T> using Local = std::unique_ptr<T, Free>;

// The user whom this process runs as.
class User {
public:
    User() {
        HANDLE token = nullptr;
        DWORD size = 0;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) fail("this user is unknown");
        const Handle owner(token);
        if (!GetTokenInformation(token, TokenUser, buffer_, sizeof(buffer_), &size)) fail("this user is unknown");
    }
    PSID sid() { return reinterpret_cast<TOKEN_USER*>(buffer_)->User.Sid; }

private:
    alignas(TOKEN_USER) char buffer_[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
};

std::wstring address(const std::string& name) {
    return L"\\\\.\\pipe\\kumi-usd." + std::wstring(name.begin(), name.end());
}

// One side of a pipe that was opened for overlapped work. Every wait ends when `stop` is set, if there is one.
class Side {
public:
    explicit Side(HANDLE pipe, HANDLE stop = nullptr)
        : pipe_(pipe), stop_(stop), done_(CreateEventW(nullptr, TRUE, FALSE, nullptr)) {
        if (!done_) fail("there are no events");
    }
    // Waits for a client.
    bool accept() {
        return run([&](OVERLAPPED* work,
                       DWORD*) { return ConnectNamedPipe(pipe_, work) || GetLastError() == ERROR_PIPE_CONNECTED; },
                   INFINITE)
            .has_value();
    }
    // A line without its end. Nothing if the other side ended, was too slow or wrote too much.
    std::optional<std::string> read_line(std::size_t limit, DWORD timeout) {
        std::string line;
        char buffer[65536];
        for (;;) {
            const auto count = run(
                [&](OVERLAPPED* work, DWORD* size) { return ReadFile(pipe_, buffer, sizeof(buffer), size, work) != 0; },
                timeout);
            if (!count || !*count) return {};
            const auto end = std::find(buffer, buffer + *count, '\n');
            line.append(buffer, end);
            if (line.size() > limit) return {};
            if (end != buffer + *count) return line;
            timeout = patience; // The rest follows.
        }
    }
    bool write(const std::string& text) {
        for (std::size_t at = 0; at < text.size();) {
            const auto count = run(
                [&](OVERLAPPED* work, DWORD* size) {
                    return WriteFile(pipe_, text.data() + at, DWORD(std::min<std::size_t>(text.size() - at, 1 << 20)),
                                     size, work) != 0;
                },
                patience);
            if (!count || !*count) return false;
            at += *count;
        }
        return true;
    }

private:
    // Starts something and waits for its end. Its size, or nothing if it failed.
    template<class F> std::optional<DWORD> run(F&& start, DWORD timeout) {
        OVERLAPPED work{};
        work.hEvent = done_.get();
        ResetEvent(done_.get());
        DWORD size = 0;
        // Also at once, because a side that never waits could not be stopped.
        if (stop_ && WaitForSingleObject(stop_, 0) == WAIT_OBJECT_0) return {};
        if (start(&work, nullptr)) {
            // ConnectNamedPipe gives no size when the client was there before.
            GetOverlappedResult(pipe_, &work, &size, FALSE);
            return size;
        }
        if (GetLastError() != ERROR_IO_PENDING) return {};
        const HANDLE events[]{done_.get(), stop_};
        const bool done = WaitForMultipleObjects(stop_ ? 2 : 1, events, FALSE, timeout) == WAIT_OBJECT_0;
        if (!done) CancelIoEx(pipe_, &work);
        // Once this returns, the system uses the buffer no more.
        if (!GetOverlappedResult(pipe_, &work, &size, TRUE) || !done) return {};
        return size;
    }
    HANDLE pipe_, stop_;
    Handle done_;
};

} // namespace

bool valid_name(const std::string& name) {
    return !name.empty() && name.size() <= 64 && std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
               c == '.';
    });
}

class PipeServer::Pipe {
public:
    explicit Pipe(const std::string& name) : stop(CreateEventW(nullptr, TRUE, FALSE, nullptr)) {
        if (!stop) fail("there are no events");
        // Full access for this user, and none for anybody else.
        LPWSTR text = nullptr;
        if (!ConvertSidToStringSidW(User().sid(), &text)) fail("this user is unknown");
        const Local<wchar_t> sid(text);
        PSECURITY_DESCRIPTOR descriptor = nullptr;
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
                (L"D:P(A;;GA;;;" + std::wstring(sid.get()) + L")").c_str(), SDDL_REVISION_1, &descriptor, nullptr))
            fail("the access cannot be limited to this user");
        const Local<void> owner(descriptor);
        SECURITY_ATTRIBUTES attributes{sizeof(attributes), descriptor, FALSE};
        handle = own(CreateNamedPipeW(address(name).c_str(),
                                      PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                      PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
                                      65536, 65536, 0, &attributes));
        if (!handle) fail("the name " + name + " is taken, perhaps by another window");
    }
    Handle stop, handle;
};

PipeServer::PipeServer(const std::string& name, std::function<void()> wake) : wake_(std::move(wake)) {
    if (!valid_name(name))
        throw std::runtime_error("The name for agents has other characters than letters, digits, _, - and .");
    pipe_ = std::make_unique<Pipe>(name);
    thread_ = std::thread([this] { serve(); });
}

PipeServer::~PipeServer() {
    SetEvent(pipe_->stop.get());
    {
        const std::lock_guard lock(mutex_);
        stopped_ = true;
    }
    answered_.notify_all();
    thread_.join();
}

void PipeServer::serve() {
    const auto pipe = pipe_->handle.get();
    const auto stopping = [&](DWORD wait) { return WaitForSingleObject(pipe_->stop.get(), wait) == WAIT_OBJECT_0; };
    while (!stopping(0)) {
        Side side(pipe, pipe_->stop.get());
        if (!side.accept()) {
            DisconnectNamedPipe(pipe);
            if (stopping(50)) return; // Not at once again, in case it goes on failing.
            continue;
        }
        if (auto line = side.read_line(request_limit, patience)) {
            {
                const std::lock_guard lock(mutex_);
                request_ = std::move(line);
                answer_.reset();
            }
            wake_();
            std::unique_lock lock(mutex_);
            answered_.wait(lock, [&] { return stopped_ || answer_; });
            if (!answer_) return;
            const auto answer = std::move(*answer_);
            lock.unlock();
            // The client ends the connection once it has read everything. Disconnecting before would drop the rest.
            if (side.write(answer + '\n')) side.read_line(0, patience);
        }
        DisconnectNamedPipe(pipe);
    }
}

std::optional<std::string> PipeServer::take() {
    const std::lock_guard lock(mutex_);
    return std::exchange(request_, std::nullopt);
}

void PipeServer::answer(std::string line) {
    {
        const std::lock_guard lock(mutex_);
        answer_ = std::move(line);
    }
    answered_.notify_all();
}

Reply ask(const std::string& name, const std::string& line) {
    using Status = Reply::Status;
    if (!valid_name(name)) return {Status::not_running};
    const auto path = address(name);
    Handle pipe;
    for (const auto until = GetTickCount64() + patience;;) {
        // The application may learn who connects, but not act as this user.
        pipe = own(CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                               FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr));
        if (pipe) break;
        if (GetLastError() != ERROR_PIPE_BUSY) return {Status::not_running};
        const auto now = GetTickCount64();
        if (now >= until) return {Status::busy};
        WaitNamedPipeW(path.c_str(), DWORD(until - now));
    }
    // Anybody can make a pipe with this name. An administrator's process may own its pipe as their group.
    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetSecurityInfo(pipe.get(), SE_KERNEL_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr,
                        &descriptor) != ERROR_SUCCESS)
        return {Status::not_running};
    const Local<void> memory(descriptor);
    if (!owner || !(EqualSid(owner, User().sid()) || IsWellKnownSid(owner, WinBuiltinAdministratorsSid)))
        return {Status::not_running};
    Side side(pipe.get());
    if (!side.write(line + '\n')) return {Status::lost};
    if (auto reply = side.read_line(reply_limit, INFINITE)) return {Status::answered, std::move(*reply)};
    return {Status::lost};
}

} // namespace kumiusd::agent
