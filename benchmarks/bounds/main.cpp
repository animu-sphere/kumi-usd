// Measures how long the bounds of a stage take after a change of prims. Needs no window or GPU; run.py starts it.
#include <workbench/workbench.hpp>
#pragma warning(push, 0)
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/stage.h>
#pragma warning(pop)
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE
using namespace kumiusd::workbench;

namespace {

template<class Run> double milliseconds(Run run) {
    const auto start = std::chrono::steady_clock::now();
    run();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

} // namespace

int main(int count, char** arguments) {
    if (count < 4) {
        std::cerr << "Usage: bounds_benchmark <output.json> <samples> <stage> [<prim path>...]\n";
        return 2;
    }
    const int samples = std::stoi(arguments[2]);
    Workbench workbench;
    std::map<std::string, std::vector<double>> times;
    Result opened;
    times["open"].push_back(milliseconds([&] { opened = workbench.execute({OpenStage{arguments[3]}}); }));
    if (opened.outcome != Outcome::succeeded) {
        for (const auto& diagnostic : opened.diagnostics) std::cerr << diagnostic.message << "\n";
        return 1;
    }
    const auto stage = workbench.stage();
    const auto whole = [&] {
        return bounds(stage, {SdfPath::AbsoluteRootPath()}, workbench.time(), workbench.display().purposes)
            .value_or(Sphere{});
    };
    const auto measure = [&](const std::string& step) {
        times[step].push_back(milliseconds([&] { (void)workbench.stage_bounds(); }));
        const auto kept = workbench.stage_bounds();
        Sphere expected;
        // What every change cost before the bounds were kept in parts.
        times["whole stage at once"].push_back(milliseconds([&] { expected = whole(); }));
        const auto tolerance = 1e-6 * expected.radius;
        if (std::abs(kept.radius - expected.radius) > tolerance ||
            (kept.center - expected.center).GetLength() > tolerance)
            throw std::runtime_error("The bounds after \"" + step + "\" differ from those of the whole stage");
    };
    try {
        measure("first");
        for (int i = 0; i < samples; ++i) {
            workbench.execute({ShowPurposes{{.guide = i % 2 == 0}}});
            measure("all parts again");
        }
        workbench.execute({ShowPurposes{{}}});
        (void)workbench.stage_bounds();
        stage->SetEditTarget(stage->GetSessionLayer());
        for (int i = 4; i < count; ++i) {
            const auto prim = stage->GetPrimAtPath(SdfPath(arguments[i]));
            if (!prim || prim.IsInstanceProxy())
                throw std::runtime_error(std::string("Cannot edit <") + arguments[i] + ">");
            for (int j = 0; j < 2 * samples; ++j) {
                const auto step = std::string(j % 2 ? "activate " : "deactivate ") + arguments[i];
                times["settle: " + step].push_back(milliseconds([&] {
                    prim.SetActive(j % 2);
                    workbench.settle();
                }));
                measure(step);
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << "\n";
        return 1;
    }
    std::ofstream file(arguments[1]);
    const char* separator = "{\n";
    for (const auto& [step, values] : times) {
        file << std::exchange(separator, ",\n") << "\"" << step << "\": [";
        for (std::size_t i = 0; i < values.size(); ++i) file << (i ? "," : "") << values[i];
        file << "]";
    }
    file << "\n}\n";
    return file.good() ? 0 : 1;
}
