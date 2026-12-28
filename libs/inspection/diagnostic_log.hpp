#pragma once

#include <usd/opened_stage.hpp>
#include <workbench/prim_rows.hpp>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>

namespace kumiusd::inspection {

// A message that the application told a person, with what it belongs to.
struct LoggedDiagnostic {
    enum class Source {
        command,     // The one with this ID.
        stage,       // A change of the stage that no command made.
        application, // Something else that a person asked for, such as saving an image.
        graphics,    // OpenUSD's renderer or the graphics API.
    };

    std::uint64_t number = 0; // From 1, in the order of the messages.
    Source source = Source::application;
    std::string_view command; // Its ID, which lasts as long as the program. Empty for other sources.
    usd::Diagnostic::Severity severity = usd::Diagnostic::Severity::error;
    std::string message;              // One line of bounded length. It can quote text from the asset, which is data.
    workbench::Revision revision = 0; // Of the stage afterwards.
    std::uint64_t frame = 0;          // The last one shown before it. 0 for none.
};

// Keeps the last messages.
class DiagnosticLog {
public:
    static constexpr std::size_t capacity = 1000;
    static constexpr std::size_t message_limit = 4000; // Characters.

    // Fills in the number.
    void add(LoggedDiagnostic);
    const std::deque<LoggedDiagnostic>& kept() const { return kept_; }
    std::uint64_t last() const { return last_; } // The number of the last message. 0 before the first.

private:
    std::deque<LoggedDiagnostic> kept_;
    std::uint64_t last_ = 0;
};

} // namespace kumiusd::inspection
