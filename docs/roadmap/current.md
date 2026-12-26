# Current: M0 — GPU presentation spike

**Objective:** show one USD scene in a native window through Kumihimo, and learn which presentation path is workable.

The design is in [GPU presentation](../architecture/gpu-presentation.md). Later milestones are in the [backlog](backlog.md). Milestones have no version numbers or dates yet.

## Order of work

The build, the SDKs except Merlin, and an [external texture in a window](../architecture/gpu-presentation.md#implemented-external-texture-in-a-window) are done.

1. Replace the test pattern with a USD scene that standard Hydra renders with Storm on the shared `HgiVulkan` device.
2. Load Merlin in the same build, first through Hydra.
3. Present through GPU copy.
4. Decide whether direct sharing is feasible.
5. Verify resize and completion handling with a renderer, and decide whether resize may keep waiting for the device to become idle.
6. Compare with usdview, following the [methodology](../performance/methodology.md).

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
| Who owns the GPU device and queues | Borrowing HgiVulkan's device is the leading [candidate](../architecture/gpu-presentation.md#constraints-to-satisfy): it presents, and it alone keeps standard Hydra on one device. Confirm it with Storm and Merlin submitting to the same queue |
| Whether direct sharing is feasible | Check leases, synchronization, image format and usage, and consumer completion. Unsupported until then |
| OpenUSD version and plugin ABI | 26.08 is [in the build](../reference/dependencies.md#openusd-sdk), and OpenUSD's own `hgiVulkan` plugin loads. Confirm with Merlin's plugin |
| Boundary between standard Hydra and the native path | Test standard renderers and the native path on the chosen SDK |
