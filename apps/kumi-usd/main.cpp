// Composition root. A USD stage that a Hydra renderer draws, shown through a Kumihimo external texture in a Win32
// window, all on the Vulkan device that OpenUSD's Hgi created. The state is the workbench's; the UI only shows it and
// requests commands.
#include "application.hpp"
#include "files.hpp"
#include "../../benchmarks/native/benchmarks.hpp"
#include "../../tests/native/native.hpp"
#include <automation/command_trace.hpp>
#include <Windows.h>
#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

using namespace kumiusd;

namespace {

// OpenUSD reads HGI_ENABLE_VULKAN while its libraries load, before any code here runs. If nobody set it, this starts the
// program again with it, so that whatever starts KumiUSD need not know of it, and gives back the exit code.
std::optional<int> restart_with_vulkan() {
    constexpr auto name = L"HGI_ENABLE_VULKAN";
    if (GetEnvironmentVariableW(name, nullptr, 0) != 0 || GetLastError() != ERROR_ENVVAR_NOT_FOUND) return {};
    const auto check = [](bool done) {
        if (!done) throw std::runtime_error("Cannot restart KumiUSD with HGI_ENABLE_VULKAN=1");
    };
    check(SetEnvironmentVariableW(name, L"1"));
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), DWORD(path.size())));
    std::wstring command_line = GetCommandLineW();
    // The job ends the second process if the first one is ended.
    const HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    check(job && SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)));
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    check(CreateProcessW(path.c_str(), command_line.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr,
                         &startup, &process));
    if (!AssignProcessToJobObject(job, process.hProcess)) {
        TerminateProcess(process.hProcess, 1);
        check(false);
    }
    ResumeThread(process.hThread);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    return int(code);
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc == 2 && std::wstring_view(argv[1]) == L"--version") {
        std::cout << "KumiUSD " KUMIUSD_VERSION << std::endl;
        return 0;
    }
    try {
        DWORD processes[2];
        const bool own_console = GetConsoleProcessList(processes, 2) == 1; // Nothing else shows what went wrong.
        if (const auto code = restart_with_vulkan()) {
            if (*code != 0 && own_console) {
                std::cerr << "\nPress Enter to close this window." << std::endl;
                std::cin.get();
            }
            return *code;
        }
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        std::vector<std::string> arguments;
        for (int i = 1; i < argc; ++i) arguments.push_back(utf8(argv[i]));
        const auto options = parse(arguments);
        if (options.stage.empty()) return 0;
        if (options.smoke && options.renderer == "KumiTestRendererPlugin")
            native::check_background_renderer(options);
        else if (options.smoke && !options.splats.empty())
            native::check_splats(options);
        else if (options.smoke && options.renderer == "HdLotusRendererPlugin")
            native::check_path_tracer(options);
        else if (options.smoke)
            native::smoke(options);
        else if (!options.scene_test.empty())
            native::scene_test(options);
        else if (!options.benchmark.empty())
            benchmarks::benchmark(options);
        else if (!options.interaction_benchmark.empty())
            benchmarks::interaction_benchmark(options);
        else if (!options.pick_benchmark.empty())
            benchmarks::pick_benchmark(options);
        else if (!options.repeat.empty()) {
            auto entries = automation::read_trace(options.repeat);
            // As for the stage, what the command line names takes the place of the first one.
            if (options.renderer_given)
                for (auto& entry : entries)
                    if (auto* use = std::get_if<workbench::UseRenderer>(&entry.request.command)) {
                        use->renderer = options.renderer;
                        break;
                    }
            Application app(options);
            const auto differences = app.repeat(entries, options.stage);
            std::cout << "Repeated " << entries.size() << " commands, with " << differences.size()
                      << " differences from the recorded ones" << std::endl;
            app.run();
        } else
            Application(options).run();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
