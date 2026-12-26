# Current: M0 — GPU presentation spike

**Objective:** show one USD scene in a native window through Kumihimo, and learn which presentation path is workable.

The design is in [GPU presentation](../architecture/gpu-presentation.md). Later milestones are in the [backlog](backlog.md). Milestones have no version numbers or dates yet.

## Order of work

1. Align the SDKs: OpenUSD, Merlin, Kumihimo, Vulkan and compiler, as listed in [dependencies](../reference/dependencies.md#points-to-reconcile).
2. Run Kumihimo's existing external texture example, then show such a texture in a Win32 Vulkan window.
3. Integrate a renderer's native or Hydra output on a small scale.
4. Present through GPU copy.
5. Decide whether direct sharing is feasible.
6. Verify resize and completion handling.
7. Compare with usdview, following the [methodology](../performance/methodology.md).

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
| Who owns the GPU device and queues | Compare the [candidates](../architecture/gpu-presentation.md#constraints-to-satisfy) against the public APIs of Kumihimo, Merlin and Hgi |
| Whether direct sharing is feasible | Check leases, synchronization, image format and usage, and consumer completion. Unsupported until then |
| OpenUSD version and plugin ABI | Build with one SDK, compiler and set of dependencies, then test plugin discovery at run time |
| Boundary between standard Hydra and the native path | Test standard renderers and the native path on the chosen SDK |
