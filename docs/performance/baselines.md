# Performance baselines

Each entry records:

- date, KumiUSD commit, and the versions or commits of OpenUSD, the renderer and Kumihimo;
- CPU, GPU, driver, OS, and power or clock settings if controlled;
- build type and relevant options, including whether validation layers were on;
- configuration and transfer path, as named in the [methodology](methodology.md#separate-renderer-and-host);
- [workload](workloads.md), resolution, AOVs and present mode;
- warmup, sample count, p50, p95 and p99;
- transfer counts, bytes and waits;
- the correctness check and its result;
- known differences between the compared configurations;
- where the raw data and the command to reproduce it are kept.

## 2026-12-27: usdview and KumiUSD

**In short:** with the same Merlin GPU copy, KumiUSD's frames were 0.7 to 0.9 ms shorter than usdview's. That halves the frame time of a trivial scene, but is about 10% of a heavy one. Compared with Merlin's CPU fallback, GPU copy makes a large difference in either host. With Storm and the heavy scene, usdview on OpenGL was faster than KumiUSD.

Milliseconds between frames without vsync: p50, with p95 and p99 in parentheses, over 900 frames in three runs.

| Configuration | Flat, 1280×720 | Flat, 2560×1440 | Instances, 1280×720 | Instances, 2560×1440 |
| --- | --- | --- | --- | --- |
| usdview, Storm, OpenGL | 1.72 (2.34, 2.71) | 1.69 (2.09, 2.41) | **8.17** (8.72, 9.29) | **9.31** (10.07, 10.39) |
| usdview, Storm, Vulkan | 1.70 (2.03, 2.33) | 2.00 (2.33, 2.60) | 10.45 (10.93, 11.49) | 11.80 (13.04, 13.29) |
| KumiUSD, Storm, Vulkan | **0.89** (1.08, 1.53) | **0.85** (1.28, 1.65) | 9.06 (9.69, 10.01) | 10.05 (10.75, 11.13) |
| usdview, Merlin, CPU fallback | 6.81 (9.06, 10.02) | 23.51 (32.57, 33.48) | 14.93 (17.89, 18.53) | 35.25 (39.95, 41.50) |
| usdview, Merlin, GPU copy | 1.56 (1.96, 2.26) | 1.84 (2.18, 2.50) | 8.45 (9.35, 10.01) | 9.27 (10.20, 10.58) |
| KumiUSD, Merlin, GPU copy | **0.88** (1.21, 1.44) | **0.99** (1.56, 2.00) | **7.62** (8.36, 8.90) | **8.40** (9.35, 9.80) |

With vsync, all six had a p50 of 16.67 ms on the flat scene at 1280×720, over 540 frames. The p95 was 16.73 to 16.74 ms in KumiUSD, 17.04 to 17.28 ms in usdview without the CPU fallback, and 18.44 ms with it.

**What the results do and do not show**

- The gap between the hosts with GPU copy is roughly constant, so it is a cost per frame of the host and not of the renderer. How it divides between Qt, Python, OpenGL interop and usdview's larger UI was not measured.
- Two usdview paths are not explained: why Storm is slower through Vulkan than through OpenGL, which concerns KumiUSD too because it always uses Vulkan, and why the CPU fallback varies between runs, by up to a third.
- KumiUSD's own color copy took 0.01 to 0.04 ms of GPU time without vsync, so these workloads give no reason to reconsider [the extra copies](../architecture/gpu-presentation.md#decision-the-extra-copies-stay).

**Conditions**

| | |
| --- | --- |
| KumiUSD | The commit that adds this entry; Release, MSVC 19.40 (v143) |
| Others | OpenUSD 26.08, Hydra Merlin 0.18.4 (`c8d5a6d731669fad4d491f8c65b5ee30809999ef`) and Kumihimo 0.11.0 at the [pinned revision](../reference/dependencies.md#reference-revisions); usdview from the same OpenUSD SDK, with PySide6 6.8.3 |
| Machine | Ryzen 9 7950X, NVIDIA RTX A5000 with driver 597.16, Windows 11 Pro 10.0.26300, 3840×2160 at 60 Hz and 100% scale |
| Power | Balanced plan; clocks not fixed. The GPU was mostly at 1695 MHz without vsync, and lower with it |
| Validation layers | Off |
| Scenes | Flat: [`flat_shapes.usda`](../../tests/fixtures/flat_shapes.usda), one moving object. Instances: 2048 instances of a sphere with 4096 quads and a moving camera, from [`make_scene.py`](../../benchmarks/usdview_comparison/make_scene.py), SHA-256 `57d15bb67c6320354a9c3b0ab4beaa2b6763c9af2d6923051053327aa8c52113` |
| Outputs | Color shown; Merlin also delivers depth, prim ID and instance ID in both hosts |
| Sampling | 60 warmup frames, then 300 per run, or 180 with vsync. The time code advances by one in every frame. Runs of the configurations were interleaved |

**Transfers and waits.** By Merlin's counters, each frame had 4 GPU copies and no CPU transfer with GPU copy, in both hosts, and 4 CPU readbacks with the CPU fallback: 14.7 MB at 1280×720 and 59 MB at 2560×1440. Storm reports no transfers. KumiUSD never waited for an idle device. Its median wait for a frame slot was 7.7 to 8.9 ms with Storm and the instances, where the GPU is the limit, and below 0.01 ms otherwise.

**Correctness.** The last image of each host was compared at the first time code. For KumiUSD against usdview, with each renderer, and for Merlin's CPU fallback against its GPU copy, fewer than 0.0005% of the pixels differed by more than 2 of 255. The area of KumiUSD's size caption was left out.

**Known differences**

- usdview draws its whole window, with the prim tree and other panels, and runs Python in every frame, as it does for its users. KumiUSD has a toolbar and a status bar.
- usdview's HUD, bounding boxes and world axes were off, and Merlin's tone mapping was off in both.
- usdview corrects color in a render pass; KumiUSD does so in its copy.
- Without vsync, KumiUSD presents in immediate mode through Vulkan, and usdview with a swap interval of 0 through OpenGL.
- The CPU fallback was obtained by running usdview on OpenGL, its default on Windows. Merlin then uses its own Vulkan device.
- GPU time was not measured in usdview, so it is missing.

Not measured: 3840×2160, input latency, loading, memory, idle cost, production scenes, Gaussian splats and other machines.

**Reproduce** with `python benchmarks/usdview_comparison/run.py <empty directory>`, after [building](../guides/build.md#usdview-comparison). The frame times of every run are in [`2026-12-27-rtx-a5000.json`](../../benchmarks/usdview_comparison/results/2026-12-27-rtx-a5000.json).
