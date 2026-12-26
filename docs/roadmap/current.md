# Current: M0 — GPU presentation spike

**Objective:** show one USD scene in a native window through Kumihimo, and learn which presentation path is workable.

The design is in [GPU presentation](../architecture/gpu-presentation.md). Later milestones are in the [backlog](backlog.md). Milestones have no version numbers or dates yet.

## Order of work

The build, the SDKs, and a [USD scene in a window](../architecture/gpu-presentation.md#implemented-a-usd-scene-in-a-window), which standard Hydra renders with Storm or [Merlin](../integrations/openusd-plugins.md#hydra-merlin) on the shared `HgiVulkan` device, are done. So is presenting through GPU copy, with the path and the waits [reported in the application](../architecture/gpu-presentation.md#what-the-status-bar-reports).

The [comparison with usdview](../performance/baselines.md#2026-12-27-usdview-and-kumiusd) is recorded too, and the decisions are made:

- [OpenUSD 26.08 and its ABI](../reference/dependencies.md#decision-openusd-2608-and-its-abi) are adopted.
- KumiUSD [renders through standard Hydra only](../architecture/gpu-presentation.md#decision-standard-hydra-only), with GPU copy on the device that HgiVulkan creates and [no direct sharing](../architecture/gpu-presentation.md#decision-no-direct-sharing-in-m0).
- Resize [keeps waiting](../architecture/gpu-presentation.md#decision-resize-keeps-waiting-for-an-idle-device) for the device to become idle.

No work remains in M0. The next step is to plan M1 from the [backlog](backlog.md) and move it here.

## Exit criteria

- One scene appears in a native window, composited with Kumihimo UI.
- There is recorded evidence of transfers, synchronization and image correctness for the path used.
- The first [baselines](../performance/baselines.md) are recorded, including usdview with Merlin's GPU copy.
- The decisions on the OpenUSD version, device ownership, direct sharing, resize and the native path are made and written into their owning pages.
- Kumihimo gaps found on the way are [reported upstream](../requirements/kumihimo-desktop.md#reporting-upstream).
