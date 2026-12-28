#include <inspection/diagnostic_log.hpp>
#include <workbench/value_text.hpp>
#include <utility>

namespace kumiusd::inspection {

void DiagnosticLog::add(LoggedDiagnostic diagnostic) {
    diagnostic.number = ++last_;
    diagnostic.message = workbench::one_line(diagnostic.message, message_limit);
    if (kept_.size() == capacity) kept_.pop_front();
    kept_.push_back(std::move(diagnostic));
}

} // namespace kumiusd::inspection
