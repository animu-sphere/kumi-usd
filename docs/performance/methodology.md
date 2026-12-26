# Performance methodology

Performance claims go no further than the recorded [baselines](baselines.md). No numeric targets, such as "N times faster", have been set.

## Keep conditions equal

A comparison uses the same hardware, OS, OpenUSD and renderer builds, scene, resolution, AOVs, render quality, camera path, and synchronization and present settings. Any condition that cannot be matched is stated with the result.

## Separate renderer and host

A difference between hosts must not be attributed to the renderer, or the reverse.

| Configuration | Purpose |
| --- | --- |
| usdview with Merlin, CPU fallback | Baseline for the traditional transfer path |
| usdview with Merlin, Hgi GPU copy | Fair comparison with the existing optimization |
| KumiUSD with standard Hydra or GPU copy | Effect of the host, and compatibility |
| KumiUSD with native direct sharing | Additional effect, if it can be achieved |
| The same renderer offscreen | Reference for the cost of the renderer itself |

## What to measure

- **Loading:** startup, stage load, first frame.
- **Frames:** steady-state frame time, CPU time, GPU time, timeline playback.
- **Interaction:** input-to-present latency, selection latency, UI update time.
- **Transfers:** number of transfers, bytes, waits.
- **Resources:** memory, cost when idle.

## How to measure

- Keep GPU timestamps and CPU timings separate. They overlap, so do not add them together.
- Warm up, repeat, and report p50, p95 and p99 with the sample count.
- Measure interactive performance with vsync separately from unthrottled throughput, where the latter is possible.
- Check correctness in the same configuration. A faster path with a wrong image is not a result.
- Record a missing sample as missing, never as zero.
- Record improvements, regressions and results with no difference.

The [workloads](workloads.md) page defines the scenes, and [baselines](baselines.md) defines what a recorded result contains.
