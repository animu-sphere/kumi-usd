#pragma once

#include <workbench/workbench.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

namespace kumiusd::automation {

class Agent;

// The files that a stage's layers were read from, to tell whether another stage has the same ones wherever they are.
struct Input {
    // Of a longer file, only this many bytes and its size count.
    static constexpr std::size_t file_limit = std::size_t(16) << 20;

    std::size_t files = 0;
    std::uint64_t digest = 0; // Of their names without directories, sizes and content.
    bool operator==(const Input&) const = default;
};
// Reads the files again. Leaves out textures and other files that are no layers.
Input read_input(const pxr::UsdStageRefPtr&);

struct TraceEntry {
    workbench::Request request;
    workbench::Revision before = 0; // The stage's revision when the command ran, or was refused.
    double time = 0;                // The session's then. 0 without a stage.
    workbench::Result result;
    std::optional<Input> input;                      // After a command that read files.
    std::optional<workbench::Permission> permission; // Of an agent, for this command.
};

// One line of JSON each. Reading throws std::runtime_error if it is not one.
std::string write_entry(const TraceEntry&);
TraceEntry read_entry(const std::string&);

// Writes each command that a workbench is given to a file, at once, so that a crash leaves those before it. The file
// holds names and paths, also of files on this computer, as the commands and messages have them.
class TraceRecorder {
public:
    // Replaces the file. Throws if that fails.
    explicit TraceRecorder(const std::filesystem::path&);
    // Records from now on, for as long as this object exists.
    void record(workbench::Workbench&);
    // Also records what an agent asks for, whether or not it becomes a command, but not the answers' content.
    void record(Agent&);
    bool failed() const { return !file_; } // Something could not be written, so that the file is not complete.

private:
    std::ofstream file_;
};

// All commands of a file or stream, without what agents asked for. A last line without its end is left out. Throws std::runtime_error, with the number
// of the line, if there is anything else than entries of the known version.
std::vector<TraceEntry> read_trace(std::istream&);
std::vector<TraceEntry> read_trace(const std::filesystem::path&);

// How a repeated command went otherwise than the recorded one.
struct Difference {
    std::size_t entry = 0; // Its position, from 0.
    std::string what;
};
// Gives the recorded commands to a workbench, each at its recorded time, and compares their outcomes, the severities of
// their messages, how they changed the revision and what files they read. Continues after a difference.
//
// `stage` is opened instead of the first one, unless it is empty. `after` is called after each command. Changes that
// something else than commands made are not repeated, and are told as differences.
// An agent's commands get the permission that they had, and the workbench keeps its own for others.
std::vector<Difference> repeat(const std::vector<TraceEntry>&, workbench::Workbench&, const std::string& stage = {},
                               const std::function<void(const TraceEntry&)>& after = {});

} // namespace kumiusd::automation
