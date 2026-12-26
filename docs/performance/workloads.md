# Performance workloads

These are the workload categories to cover. The first [baseline](baselines.md) covers animation and camera motion with two synthetic scenes. Scenes for the others have not been selected; each needs a license that allows its use, a fixed source and a checksum.

| Workload | Exercises |
| --- | --- |
| Static scene | Presentation overhead; idle cost |
| Continuous camera motion | Steady-state frame time; input-to-present latency |
| Animation | Timeline playback; stage-to-renderer updates |
| Large meshes and many instances | Stage load, prim tree, renderer scaling |
| 3D Gaussian splats | GPU-heavy rendering; the 3DGS plugins with Merlin |
| 4K output | Transfer bandwidth |
| Color only, and color with depth and ID | Cost of each AOV; on-demand readback |
| Continuous resize | Reallocation, retirement, in-flight resources |
| Hidden or minimized | Whether work stops when nothing is visible |
| Multiple viewports | Several products per frame. Only once supported |

Cover static, camera motion, 4K, AOV and resize workloads first, because they test the [first fast path](../architecture/gpu-presentation.md#acceptance-criteria-for-the-first-fast-path).
