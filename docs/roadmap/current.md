# Current: M0 — GPU presentation spike

**Objective:** show one USD scene in a native window through Kumihimo, and learn which presentation path is workable.

The design is in [GPU presentation](../architecture/gpu-presentation.md). Later milestones are in the [backlog](backlog.md). Milestones have no version numbers or dates yet.

## Order of work

The build, the SDKs, and a [USD scene in a window](../architecture/gpu-presentation.md#implemented-a-usd-scene-in-a-window), which standard Hydra renders with Storm or [Merlin](../integrations/openusd-plugins.md#hydra-merlin) on the shared `HgiVulkan` device, are done.

1. Present through GPU copy, with evidence. The test confirms from Merlin's counters that no image passes through the CPU. What remains is to report the path and the CPU and GPU waits in the application, and to decide about the [extra copies](../architecture/gpu-presentation.md#implemented-a-usd-scene-in-a-window): color is copied twice, and depth and IDs are copied unread.
2. Decide whether direct sharing is feasible.
3. Decide whether resize may keep waiting for the device to become idle.
4. Compare with usdview, following the [methodology](../performance/methodology.md).

The standard Hydra path is kept throughout. If direct sharing turns out not to be feasible, M0 still evaluates the performance and compatibility of GPU copy.

## Exit criteria

- One scene appears in a native window, composited with Kumihimo UI.
- There is recorded evidence of transfers, synchronization and image correctness for the path used.
- The first [baselines](../performance/baselines.md) are recorded, including usdview with Merlin's GPU copy.
- The decisions below are made and written into their owning pages.
- Kumihimo gaps found on the way are [reported upstream](../requirements/kumihimo-desktop.md#reporting-upstream).

## Decisions to make

| Decision | How to decide |
| --- | --- |
| Who owns the GPU device and queues | Borrowing HgiVulkan's device is the leading [candidate](../architecture/gpu-presentation.md#constraints-to-satisfy): it presents, it alone keeps standard Hydra on one device, and Storm, Merlin and the UI submit to its one queue without validation errors. Make the decision with direct sharing, which may need another owner |
| Whether direct sharing is feasible | Check leases, synchronization, image format and usage, and consumer completion. Unsupported until then |
| OpenUSD version and plugin ABI | 26.08 is [in the build](../reference/dependencies.md#openusd-sdk), and `hgiVulkan`, `hdStorm` and Merlin's plugin load and render. What remains is to adopt it |
| Boundary between standard Hydra and the native path | Test standard renderers and the native path on the chosen SDK |
