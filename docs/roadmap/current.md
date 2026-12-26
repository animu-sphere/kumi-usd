# Current: M0 — GPU presentation spike

**Objective:** show one USD scene in a native window through Kumihimo, and learn which presentation path is workable.

The design is in [GPU presentation](../architecture/gpu-presentation.md). Later milestones are in the [backlog](backlog.md). Milestones have no version numbers or dates yet.

## Order of work

The build, the SDKs, and a [USD scene in a window](../architecture/gpu-presentation.md#implemented-a-usd-scene-in-a-window), which standard Hydra renders with Storm or [Merlin](../integrations/openusd-plugins.md#hydra-merlin) on the shared `HgiVulkan` device, are done. So is presenting through GPU copy, with the path and the waits [reported in the application](../architecture/gpu-presentation.md#what-the-status-bar-reports).

The [comparison with usdview](../performance/baselines.md#2026-12-27-usdview-and-kumiusd) is recorded too. What remains is to make the [decisions below](#decisions-to-make).

The standard Hydra path is kept throughout. M0 uses GPU copy on the device that HgiVulkan creates, and [does not adopt direct sharing](../architecture/gpu-presentation.md#decision-no-direct-sharing-in-m0). Resize [keeps waiting](../architecture/gpu-presentation.md#decision-resize-keeps-waiting-for-an-idle-device) for the device to become idle.

## Exit criteria

- One scene appears in a native window, composited with Kumihimo UI.
- There is recorded evidence of transfers, synchronization and image correctness for the path used.
- The first [baselines](../performance/baselines.md) are recorded, including usdview with Merlin's GPU copy.
- The decisions below are made and written into their owning pages.
- Kumihimo gaps found on the way are [reported upstream](../requirements/kumihimo-desktop.md#reporting-upstream).

## Decisions to make

| Decision | How to decide |
| --- | --- |
| OpenUSD version and plugin ABI | 26.08 is [in the build](../reference/dependencies.md#openusd-sdk), and `hgiVulkan`, `hdStorm` and Merlin's plugin load and render. What remains is to adopt it |
| Boundary between standard Hydra and the native path | Test standard renderers and the native path on the chosen SDK |
