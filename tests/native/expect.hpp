#pragma once

#include <application.hpp>
#include <cstdint>
#include <string>

namespace kumiusd::native {

void expect(bool condition, const std::string& message);
void expect_no_errors(Application& app, const char* when);
// Proves that validation errors reach take_errors(), so that their absence later means something.
void expect_validation(Application& app);
RendererTransfers merlin_transfers(const Application& app);
// Merlin's images reached Hydra by copies on the GPU alone.
RendererTransfers check_merlin_transfers(const Application& app);
// Every frame copied each output once. OpenUSD asks renderers other than Storm for depth and IDs besides color, of which
// Merlin provides depth, prim ID and instance ID. Each has 4 bytes per pixel.
void check_merlin_copies(const Application& app, const RendererTransfers& before, std::uint64_t frames);

} // namespace kumiusd::native
