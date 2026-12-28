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

## 2026-12-28: more columns and sideways scrolling in the prim tree

**In short:** the columns for visibility, guides and draw mode, and scrolling sideways, make the prim tree slower. With 100,000 prims below one expanded parent, expanding it takes 294 ms instead of 207, and showing a deactivated prim 56 instead of 30.

In milliseconds from the input until the frame that shows it is submitted: p50, with p95 and p99 in parentheses, over 30 samples in three runs.

| Step | | 1,000 prims | 10,000 prims | 100,000 prims |
| --- | --- | --- | --- | --- |
| Expand the parent of all prims | Before | 15.5 (17.6, 29.5) | 27.5 (33.0, 36.2) | 207.0 (222.9, 222.9) |
| Expand the parent of all prims | Now | 20.9 (26.0, 32.3) | 37.1 (43.0, 43.3) | 294.1 (309.0, 311.9) |
| Deactivate a prim that has a row | Before | 6.5 (8.5, 8.6) | 9.0 (13.5, 15.0) | 30.1 (34.6, 34.8) |
| Deactivate a prim that has a row | Now | 13.7 (16.1, 17.2) | 17.6 (19.3, 19.8) | 56.0 (57.0, 57.9) |
| Select a prim | Before | 15.7 (18.0, 25.7) | 15.9 (21.1, 23.2) | 16.0 (20.1, 22.5) |
| Select a prim | Now | 19.6 (21.5, 22.6) | 19.5 (24.6, 26.1) | 21.1 (24.5, 25.3) |
| Scroll the tree | Before | 9.8 (10.9, 11.1) | 9.1 (12.7, 13.5) | 9.7 (12.3, 14.9) |
| Scroll the tree | Now | 13.1 (16.7, 17.7) | 12.2 (13.3, 14.4) | 12.5 (14.9, 16.8) |
| End a search | Before | 14.6 (17.8, 18.9) | 26.9 (32.6, 33.1) | 208.8 (237.0, 265.3) |
| End a search | Now | 19.2 (25.5, 25.5) | 34.8 (38.5, 38.7) | 284.3 (299.0, 309.5) |

- **"Before" was not measured anew.** It is the record of the [next entry](#2026-12-28-kumihimo-0115-and-merlin-0186), with Kumihimo 0.11.5 instead of 0.11.8. Steps that do not concern the tree also took longer this time, so a part of each difference is not due to the columns. It was not separated.
- **Sideways scrolling was not measured apart from the columns.** An earlier build of the same day with the columns alone took 48 ms for deactivating with 100,000 prims, and 320 for expanding.
- **Reading the columns from several threads helped.** In single runs with five samples and 100,000 prims, before the frame, expanding took 379 ms with one thread and 319 with several, and deactivating 107 and 45.

**Conditions.** Otherwise as for the next entry, with the KumiUSD commit that adds this one, Storm, and driver 597.16. All prims are of the type Scope, so each has a visibility, and none is animated.

**Correctness.** The tests `workbench` and `ui` compare the rows and the panel after random edits with new ones.

Not measured: animated visibility, deep hierarchies, models, and other machines.

**Reproduce** with the [interaction benchmark](../guides/build.md#interaction-benchmark). All samples are in [`2026-12-28-rtx-a5000-prim-columns.json`](../../benchmarks/interaction/results/2026-12-28-rtx-a5000-prim-columns.json).

## 2026-12-28: Kumihimo 0.11.5 and Merlin 0.18.6

**In short:** with 100,000 prims, a deactivated prim shows after 30 ms instead of 240, because the prim tree now makes only the rows that differ. With Merlin, a pick takes 1 ms at 1280×720 and 4 ms at 2560×1440 instead of 48 and 213. A highlight with Merlin takes a quarter to 40% of the time, but still 12 to 77 ms a frame.

**Deactivating a prim that has a row,** in milliseconds from the change until the frame that shows it is submitted: p50, with p95 and p99 in parentheses, over 30 samples in three runs.

| | 1,000 prims | 10,000 prims | 100,000 prims |
| --- | --- | --- | --- |
| Before, with Kumihimo 0.11.4 | 7.4 (9.5, 9.6) | 21.5 (24.4, 28.0) | 239.7 (256.9, 264.5) |
| Kumihimo 0.11.5 alone | 7.9 (9.6, 12.7) | 21.4 (25.6, 25.7) | 215.0 (234.9, 256.0) |
| And [only the rows that differ](https://github.com/animu-sphere/kumihimo/issues/689) | 6.5 (8.5, 8.6) | 9.1 (13.5, 15.0) | 30.2 (34.6, 34.8) |

- **What remains** with 100,000 prims is 27 ms before the frame. It includes reading all rows and comparing them with the former ones. Its parts were not separated.
- **Steps that change many rows cost about what they did,** because all rows are made again then: expanding 100,000 prims took 207 ms instead of 221, and ending a search 209 instead of 220, with overlapping ranges.
- The medians of the other steps differed by less than 3 ms, except opening the stage and a search without a match with 100,000 prims, and opening with 10,000. These were shorter, with overlapping ranges for 100,000.

**Picking and highlighting with Merlin,** in milliseconds: p50, with p95 and the maximum in parentheses, over 50 samples in one run.

| Scene, viewport | Merlin | Pick | Frame | Frame with a highlight |
| --- | --- | --- | --- | --- |
| Flat, 1280×720 | 0.18.5 | 48.0 (49.8, 50.2) | 1.0 (2.0, 2.2) | 49.8 (52.0, 52.8) |
| | 0.18.6 | 1.1 (1.6, 1.9) | 0.8 (1.2, 1.8) | 12.4 (16.3, 24.6) |
| Flat, 2560×1440 | 0.18.5 | 213.1 (215.4, 216.2) | 1.1 (14.2, 23.5) | 194.1 (197.2, 200.2) |
| | 0.18.6 | 4.0 (4.7, 6.5) | 0.9 (1.5, 1.8) | 46.8 (55.1, 56.2) |
| Spheres, 1280×720 | 0.18.5 | 48.3 (49.9, 50.3) | 7.4 (13.6, 15.4) | 55.1 (63.1, 64.3) |
| | 0.18.6 | 1.1 (1.5, 1.7) | 7.7 (8.3, 8.6) | 21.2 (22.3, 27.0) |
| Spheres, 2560×1440 | 0.18.5 | 213.2 (219.2, 219.5) | 8.4 (9.4, 10.0) | 248.5 (258.0, 259.7) |
| | 0.18.6 | 4.0 (4.8, 4.9) | 8.3 (8.7, 9.1) | 76.7 (80.6, 105.7) |

- **A pick with Merlin is now quicker than with Storm on the spheres,** where Storm took 12.5 and 13.2 ms, and about the same on the flat scene at 2560×1440. Storm was measured again after the change only, and its medians were within 0.4 ms of the [earlier ones](#2026-12-28-picking).
- **A highlight stays slow because of OpenUSD, not Merlin.** [`HdxColorizeSelectionTask`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdx/colorizeSelectionTask.cpp) visits every pixel on the CPU. In a separate run with OpenUSD's trace, over 58 frames, that task took 11.8 to 14.1 ms a frame by itself at 1280×720 and 41.9 to 51.8 ms at 2560×1440. Merlin's two downloads in it took 0.8 and 5.2 ms, and creating the image's texture 0.2 and 0.7 ms.

**Conditions.** As for the [interaction](#2026-12-28-bounds-after-a-change-of-prims) and for [picking](#2026-12-28-picking), with the KumiUSD commit that adds this entry, Kumihimo 0.11.5 and Hydra Merlin 0.18.6. "Before" is the parent commit, with Kumihimo 0.11.4 and Hydra Merlin 0.18.5. The three programs of the first table took turns in each run. The scenes are the same.

**Correctness.** Storm and Merlin 0.18.6 hit the same prim and instance at every point. The test `ui` compares the changed rows of the prim tree with rows made anew, after random edits.

Not measured: many separate changes at once, frame rates and the comparison with usdview with the new versions, and other machines.

**Reproduce** with the [interaction](../guides/build.md#interaction-benchmark) and [picking](../guides/build.md#picking-benchmark) benchmarks. All samples are in [`benchmarks/interaction/results`](../../benchmarks/interaction/results) and [`benchmarks/picking/results`](../../benchmarks/picking/results), in the files whose names have the new versions.

## 2026-12-28: bounds after a change of prims

**In short:** after a change of prims, KumiUSD measures only the parts of the stage that it can affect. In the Moana Island Scene this takes 2.6 ms for a small element, and 0.88 s for the slowest, instead of about 1 s for any. With 100,000 prims, a deactivated prim shows after 0.24 s instead of 0.45 s. Measuring everything takes longer than before on a flat stage.

**The bounds alone,** in milliseconds: p50, with the maximum in parentheses. Each element was deactivated and activated nine times in three runs. Deactivating one took 0.2 ms or less, because nothing is left to measure.

| Moana Island Scene | Bounds | Edit and settle |
| --- | --- | --- |
| Whole stage at once, as after every change before (102 samples) | 990.6 (1230.2) | |
| Activate `isKava` | 2.6 (2.7) | 17.7 (18.6) |
| Activate `isBeach` | 17.5 (26.6) | 6.3 (6.9) |
| Activate `isMountainB` | 49.8 (57.3) | 7.4 (7.5) |
| Activate `isCoral` | 215.1 (223.3) | 268.1 (271.3) |
| Activate `isDunesB` | 881.1 (927.8) | 84.7 (87.9) |

| Measuring everything | Whole stage at once | In parts |
| --- | --- | --- |
| Moana Island Scene | 990.6 (1230.2) | 1067.4 (1155.0) |
| 100,000 prims without geometry, below one parent | 227.7 (242.6) | 336.1 (350.9) |

**In the application,** milliseconds from the change until the frame that shows it is submitted: p50, with p95 and p99 in parentheses, over 30 samples in three runs. "Before" is the parent commit's `libs`, measured right after "After" on the same machine.

| Deactivate a prim that has a row | 1,000 prims | 10,000 prims | 100,000 prims |
| --- | --- | --- | --- |
| Before | 9.1 (11.1, 11.4) | 39.6 (42.4, 43.3) | 450.4 (461.4, 469.2) |
| After | 6.8 (7.9, 8.9) | 22.2 (25.6, 26.6) | 235.2 (253.6, 267.9) |

- **What was saved** is in the frame: 2.8 ms at the median instead of 220.5 with 100,000 prims.
- **What remains** with 100,000 prims is 232 ms before the frame, for the rows. Reading them took 12 ms in a separate program. Kumihimo alone took about 45 ms to take in 100,000 rows of which one differs, and making such rows about 100 ms, reported as [kumihimo#689](https://github.com/animu-sphere/kumihimo/issues/689). The rest was not separated. It is [much less since](#2026-12-28-kumihimo-0115-and-merlin-0186).
- **`isDunesB` stays slow** because one point instancer in it, `xgTreeFill`, takes most of the time. Why was not examined.
- **Measuring everything in parts costs more when there are many parts.** It happens when a stage is opened, when the shown purposes change, and at the first change of prims after the time has moved. Opening the stage with 100,000 prims took 1334 ms at the median instead of 1288, over nine samples whose ranges overlap.
- **The first measurement after opening** took 347 to 996 ms with 100,000 prims, in three samples. The spread was not explained.
- The other steps of the interaction benchmark differed by less than their spread.

| | |
| --- | --- |
| Versions | The KumiUSD commit that adds this entry, and the [pinned dependencies](../reference/dependencies.md) |
| Machine | Ryzen 9 7950X, NVIDIA RTX A5000 with driver 597.16, Windows 11 Pro 10.0.26300. Clocks and power were not controlled |
| Build | Release, without validation layers |
| Scenes | [Moana Island Scene](workloads.md#moana-island-scene). 100,000 prims from [`make_scene.py`](../../benchmarks/interaction/make_scene.py) with 10 attributes, SHA-256 `2dc7149f6811011f1cca0fcf147be1f076fb465dffdd05cf8a359d765bf5dda1`; in the application, the scenes [below](#2026-12-27-prim-tree-and-properties) |
| Correctness | After every step, the bounds in parts were those of the whole stage measured at once, within a millionth of their radius |

Not measured: the island in the application, loading payloads and switching variants, many changes at once, animated stages, and other machines.

**Reproduce** with `python benchmarks/bounds/run.py <empty directory> --island <island.usda> --samples 3`, after [building](../guides/build.md#bounds-benchmark), and with the [interaction benchmark](../guides/build.md#interaction-benchmark). All samples are in [`2026-12-28-rtx-a5000.json`](../../benchmarks/bounds/results/2026-12-28-rtx-a5000.json), [`2026-12-28-rtx-a5000-bounds-in-parts.json`](../../benchmarks/interaction/results/2026-12-28-rtx-a5000-bounds-in-parts.json) and [`2026-12-28-rtx-a5000-bounds-in-parts-before.json`](../../benchmarks/interaction/results/2026-12-28-rtx-a5000-bounds-in-parts-before.json).

## 2026-12-28: usdview and KumiUSD with real scenes

**In short:** with Pixar's Kitchen Set and the Open Chess Set, KumiUSD had the shortest frames of all configurations. Compared with usdview on the same renderer and Hgi, its median was 0.4 to 0.8 ms shorter with Merlin and 0.7 to 1.4 ms shorter with Storm. None of these four cases was slower in KumiUSD, unlike the [synthetic instances with Storm](#2026-12-27-usdview-and-kumiusd).

Milliseconds between frames without vsync: p50, with p95 and p99 in parentheses, over 900 frames in three runs.

| Configuration | Kitchen, 1280×720 | Kitchen, 2560×1440 | Chess, 1280×720 | Chess, 2560×1440 |
| --- | --- | --- | --- | --- |
| usdview, Storm, OpenGL | 1.87 (2.30, 2.65) | 1.86 (2.30, 2.54) | 6.72 (7.51, 8.11) | 14.89 (15.62, 15.94) |
| usdview, Storm, Vulkan | 2.01 (2.30, 2.52) | 2.69 (3.20, 3.52) | 5.20 (5.71, 6.00) | 10.28 (10.89, 11.44) |
| KumiUSD, Storm, Vulkan | **1.30** (1.64, 1.74) | **1.52** (2.08, 2.42) | **3.83** (4.54, 5.23) | **8.84** (9.71, 10.20) |
| usdview, Merlin, CPU fallback | 10.54 (12.31, 21.30) | 26.79 (37.25, 60.78) | 8.08 (9.52, 16.25) | 24.51 (45.13, 66.89) |
| usdview, Merlin, GPU copy | 4.77 (5.68, 6.86) | 5.29 (5.99, 6.42) | 3.00 (3.40, 3.73) | 4.16 (4.75, 5.19) |
| KumiUSD, Merlin, GPU copy | **4.32** (5.05, 5.98) | **4.52** (5.37, 6.04) | **2.61** (3.01, 3.30) | **3.49** (4.04, 4.33) |

**What the results do and do not show**

- **The choice of the renderer matters more than the host.** Storm is faster than Merlin on the kitchen, and Merlin than Storm on the chess set. The renderers do not draw the same image, so this does not rank them: Merlin leaves out the subsurface scattering of the chess pieces, and it [culls](https://github.com/animu-sphere/hydra-merlin/blob/ed2df9fd741bb668bd0b5c6dd2a49f9093924dc7/docs/reference/support-matrix.md) the back faces of the kitchen's single-sided meshes, which Storm draws.
- **Which Hgi is faster with Storm depends on the scene.** In usdview, Vulkan was faster than OpenGL on the chess set, and slower on the kitchen, as on the synthetic instances. Why is still unknown.
- **The time is spent in different places.** With Storm and the chess set, KumiUSD waited 2.2 and 6.6 ms for a frame slot at the median, so the GPU is the limit. In the other cases with KumiUSD this wait was below 0.5 ms, and most of a frame with Merlin passed inside the call that renders.
- The larger gap with Storm and the chess set, about 1.4 ms, was not examined.

**Conditions.** As in the [earlier comparison](#2026-12-27-usdview-and-kumiusd), including the known differences, except:

| | |
| --- | --- |
| Versions | The KumiUSD commit that adds this entry, and the [pinned dependencies](../reference/dependencies.md): Hydra Merlin 0.18.5 and Kumihimo 0.11.4 |
| Scenes | [Kitchen Set and Open Chess Set](workloads.md#published-scenes), with the camera light and a camera that moves around them. Nothing else moves |
| Layout | KumiUSD's window now also has the property list, the inspector and the timeline |
| Vsync | Only without |

**Transfers and waits.** By Merlin's counters, each frame had 4 GPU copies and no CPU transfer with GPU copy, in both hosts, and 4 CPU readbacks with the CPU fallback. KumiUSD never waited for an idle device, and its own color copy took 0.01 to 0.04 ms of GPU time.

**Correctness.** The last images were compared at the first time code: KumiUSD with usdview for each renderer, and in usdview Merlin's two transfer paths and Storm's two Hgi. At most 0.003% of the pixels differed by more than 2 of 255, and 0.03% between Storm's OpenGL and Vulkan. KumiUSD's size caption and the last row, within which its view ends, were left out.

The first trial failed this check, and two causes were fixed before the measurement:

- KumiUSD's view could skip a row in the middle of the image and shift what is below by a pixel. It now shows [every pixel as it is](../architecture/gpu-presentation.md#implemented-a-usd-scene-in-a-window).
- The script that grabs usdview's image divided the colors of transparent prims by their alpha.

Not measured: 3840×2160, input latency, loading, first frame, memory, idle cost, picking and changes of the stage on these scenes, Gaussian splats and other machines.

**Reproduce** with `python benchmarks/usdview_comparison/run.py <empty directory> --kitchen <Kitchen_set.usd> --chess <chess_set.usda>`, after [building](../guides/build.md#usdview-comparison). The frame times of every run are in [`2026-12-28-rtx-a5000-real-scenes.json`](../../benchmarks/usdview_comparison/results/2026-12-28-rtx-a5000-real-scenes.json).

## 2026-12-28: picking

**In short:** a pick takes 3 to 13 ms with Storm, depending on the scene. With Merlin 0.18.5 it takes 49 ms at 1280×720 and 215 ms at 2560×1440, because OpenUSD reads whole images back. A highlight costs Storm under 1 ms a frame, and Merlin about as much as a pick. Merlin 0.18.6 is [much faster](#2026-12-28-kumihimo-0115-and-merlin-0186).

Milliseconds: p50, with p95 and the maximum in parentheses, over 50 samples in one run.

| Scene, viewport | Renderer | Pick | Frame | Frame with a highlight |
| --- | --- | --- | --- | --- |
| Flat, 1280×720 | Storm | 3.3 (3.9, 4.4) | 1.0 (1.1, 1.1) | 1.4 (1.5, 1.6) |
| | Merlin | 48.8 (50.5, 51.2) | 1.0 (2.2, 2.4) | 50.4 (52.3, 53.1) |
| Flat, 2560×1440 | Storm | 3.3 (3.9, 3.9) | 1.0 (1.1, 1.1) | 1.4 (1.6, 1.7) |
| | Merlin | 215.5 (217.6, 218.3) | 1.0 (13.8, 14.1) | 195.7 (197.6, 198.3) |
| Spheres, 1280×720 | Storm | 12.7 (14.1, 14.3) | 9.0 (9.4, 10.2) | 9.3 (9.8, 9.9) |
| | Merlin | 49.4 (51.2, 51.7) | 7.6 (16.3, 16.6) | 53.8 (64.1, 67.7) |
| Spheres, 2560×1440 | Storm | 13.2 (14.4, 14.6) | 9.8 (10.5, 10.8) | 10.5 (11.4, 17.5) |
| | Merlin | 215.4 (218.2, 218.6) | 8.5 (9.3, 9.7) | 251.9 (257.3, 258.0) |

- **A pick is timed right after a frame was submitted,** so it includes waiting for what the GPU still draws. Each pick is at another point of a 10×5 grid.
- **Merlin's picks are the first in an image.** Further ones in the same image need no download; they were not measured.
- **One run is not enough for a p99** or for differences below about 1 ms. The first pick, which compiles shaders with Storm, is in the warmup and was not measured.
- Merlin 0.18.5 took long because HgiVulkan reads back through [memory that the CPU reads slowly](https://github.com/animu-sphere/hydra-merlin/issues/231). usdview was not measured.

| | |
| --- | --- |
| Versions | The KumiUSD commit that adds this entry, and the [pinned dependencies](../reference/dependencies.md) |
| Machine | NVIDIA RTX A5000 with driver 597.16, Windows 11 Pro 10.0.26300. Clocks and power were not controlled |
| Build | Release, without validation layers |
| Scenes | Flat: [`flat_shapes.usda`](../../tests/fixtures/flat_shapes.usda). Spheres: 2048 instances from [`make_scene.py`](../../benchmarks/usdview_comparison/make_scene.py), SHA-256 `57d15bb67c6320354a9c3b0ab4beaa2b6763c9af2d6923051053327aa8c52113`. The time stands still, seen by the scene's camera |
| Presentation | Without vertical synchronization, 8 warmup frames |
| Correctness | Both renderers hit the same prim and instance at every point, and a highlight was active. The pixels of a highlight are checked by the native tests, not here |

**Reproduce** with `python benchmarks/picking/run.py <empty directory>`, after [building](../guides/build.md#picking-benchmark). All samples are in [`2026-12-28-rtx-a5000.json`](../../benchmarks/picking/results/2026-12-28-rtx-a5000.json).

## 2026-12-27: prim tree with a type column

**In short:** the prim tree became a striped table with the type of each prim. Selecting a prim now takes 10 to 11 ms at the median instead of 5, and expanding a parent of 100,000 prims 0.22 s instead of 0.15 s.

The same measurement as [below](#2026-12-27-prim-tree-and-properties). "Before" is the "After" of the [next entry](#2026-12-27-changes-on-the-stage). Milliseconds from the input until the frame that shows its effect is submitted: p50, with p95 and p99 in parentheses.

| Step | | 1,000 prims | 10,000 prims | 100,000 prims |
| --- | --- | --- | --- | --- |
| Expand the parent of all prims | Before | 5.7 (6.1, 6.1) | 15.3 (17.7, 17.8) | 146.0 (159.5, 160.5) |
| | After | 11.2 (12.7, 12.7) | 22.6 (25.4, 25.4) | 217.5 (223.7, 223.7) |
| Collapse it | Before | 4.6 (5.4, 6.2) | 5.4 (6.1, 6.4) | 18.3 (19.9, 31.2) |
| | After | 7.9 (9.3, 9.3) | 9.3 (10.7, 10.7) | 27.3 (30.2, 30.2) |
| Select a prim | Before | 4.6 (5.3, 6.0) | 4.6 (5.3, 5.4) | 4.9 (5.6, 5.6) |
| | After | 10.6 (12.2, 12.2) | 10.1 (10.3, 10.3) | 10.7 (10.9, 10.9) |
| Scroll the tree by one notch | Before | 3.2 (3.9, 4.7) | 3.4 (4.3, 4.5) | 3.3 (4.1, 4.3) |
| | After | 6.7 (7.7, 7.7) | 6.4 (7.7, 7.7) | 6.7 (8.7, 8.7) |
| End the search | Before | 6.3 (7.3, 7.5) | 15.2 (18.0, 32.4) | 149.2 (162.5, 165.0) |
| | After | 9.7 (10.5, 10.5) | 22.4 (27.1, 27.1) | 213.7 (219.8, 219.8) |
| Deactivate a prim that has a row | Before | 5.5 (6.0, 6.2) | 33.7 (36.4, 36.6) | 379.4 (408.7, 415.1) |
| | After | 7.9 (8.4, 8.4) | 39.2 (40.9, 40.9) | 454.5 (471.1, 471.1) |

- **"After" has only one run** of 10 samples for each step, "Before" 30 in three runs. The two were not interleaved.
- **The new layout changed at the same time:** the window is larger, with an inspector and more menus. How much of the difference comes from it, from the second column and from Kumihimo's table was not separated.

The conditions and the checks are otherwise those of the next entry, with the KumiUSD commit that adds this entry and a window of 1280×840. The samples, also of the other steps, are in [`2026-12-27-rtx-a5000-prim-table.json`](../../benchmarks/interaction/results/2026-12-27-rtx-a5000-prim-table.json).

## 2026-12-27: changes on the stage

**In short:** after a change of a value that nothing shown depends on, KumiUSD submits the next frame in about 1 ms, whatever the size of the stage. It took 0.37 s with 100,000 prims when every change read all rows and the bounds again. A change that adds, removes or deactivates prims still takes as long as before; it was [improved later](#2026-12-28-bounds-after-a-change-of-prims).

The same measurement as [below](#2026-12-27-prim-tree-and-properties), with a new step that deactivates a prim, and with Kumihimo 0.11.3. "Before" is the parent commit's `libs` with the new step, measured right after "After" on the same machine. Milliseconds from the change until the frame that shows it is submitted: p50, with p95 and p99 in parentheses, over 30 samples in three runs.

| Step | | 1,000 prims | 10,000 prims | 100,000 prims |
| --- | --- | --- | --- | --- |
| Set an attribute on the stage | Before | 4.6 (6.0, 6.1) | 33.2 (35.5, 35.6) | 372.9 (389.7, 392.8) |
| | After | 0.9 (1.5, 2.0) | 1.1 (1.3, 1.3) | 1.2 (2.5, 2.9) |
| Deactivate a prim that has a row | Before | 5.4 (6.7, 7.2) | 33.7 (34.7, 39.0) | 381.8 (405.3, 407.1) |
| | After | 5.5 (6.0, 6.2) | 33.7 (36.4, 36.6) | 379.4 (408.7, 415.1) |

- **What was saved.** At 100,000 prims, 149 ms was before the frame, for the rows and the panel that takes them in, and 223 ms in the frame. Measuring the bounds of the same stage alone, from Python, took 186 to 236 ms, so they account for most of the frame.
- **What remains.** When prims change, the bounds of the whole stage are measured again, and all rows are read again if one of them can differ. At 100,000 prims this takes 221 and 158 ms. Loading payloads and switching variants change prims, so they will cost this too.
- The other steps differed by less than their spread.
- **Not measured:** an attribute that the bounds or the shown properties depend on, stages with geometry, many changes at once, and production stages.

The conditions, the scenes and the checks are those [below](#2026-12-27-prim-tree-and-properties). The samples are in [`2026-12-27-rtx-a5000-stage-changes.json`](../../benchmarks/interaction/results/2026-12-27-rtx-a5000-stage-changes.json) and [`2026-12-27-rtx-a5000-stage-changes-before.json`](../../benchmarks/interaction/results/2026-12-27-rtx-a5000-stage-changes-before.json).

## 2026-12-27: properties with Kumihimo 0.11.3

**In short:** with Kumihimo 0.11.3 and shared rows in the property list, a new value among 5,001 properties took 5 ms at the median instead of 11 to 12, and scrolling them 3.5 ms instead of 6 to 7.

The same measurement as [below](#2026-12-27-prim-tree-and-properties), repeated after the move from Kumihimo 0.11.2. Milliseconds from the input until the frame that shows its effect is submitted: p50, with p95 and p99 in parentheses. "Before" is the entry below.

| Step | | 1,000 prims | 10,000 prims | 100,000 prims |
| --- | --- | --- | --- | --- |
| Show 5,001 properties | Before | 26.6 (29.1, 29.3) | 27.2 (29.3, 29.4) | 27.5 (28.8, 29.5) |
| | After | 20.1 (22.0, 23.2) | 20.2 (22.2, 27.0) | 21.0 (24.2, 28.0) |
| Scroll them by one notch | Before | 6.1 (7.6, 8.8) | 6.4 (7.9, 9.1) | 6.6 (8.6, 9.4) |
| | After | 3.5 (3.9, 4.3) | 3.6 (4.2, 4.6) | 3.6 (3.8, 4.2) |
| Change the time, with one of them animated | Before | 12.4 (13.8, 14.3) | 11.9 (13.6, 15.7) | 11.2 (14.0, 15.5) |
| | After | 4.7 (5.4, 5.6) | 4.7 (5.5, 5.7) | 4.8 (5.7, 7.4) |
| Set an attribute on the stage | Before | 4.7 (5.8, 6.9) | 36.4 (40.5, 41.6) | 417.7 (476.4, 659.5) |
| | After | 5.5 (6.1, 6.5) | 33.7 (36.6, 37.9) | 369.5 (385.3, 404.1) |

**What the results do and do not show**

- The version and the use of [shared rows](https://github.com/animu-sphere/kumihimo/issues/662) changed together, so their shares are not separated.
- Setting an attribute with 1,000 prims took 0.8 ms longer. The medians of the six sets of runs lay between 4.4 and 5.6 ms, so whether this is a regression is open.
- Some other steps with 100,000 prims were also shorter, by up to about a quarter at the median. Nothing here was meant to change them, and the conditions of the two entries were not interleaved, so this is not claimed as an improvement.

**Conditions.** As below, except: Kumihimo 0.11.3 (`5cca7ca9156ab084bf7bb394af28e4d89c02515e`), the KumiUSD commit that adds this entry, and 18 runs in six sets, so 180 samples of each step, or 54 of opening. Each set started after the CPU had been idle for 30 seconds. Three earlier sets are left out: one was made before the last change to the code, and two while other programs were building. Correctness was checked in the same way, and the same things were not measured.

The times of every sample, also of the other steps, are in [`2026-12-27-rtx-a5000-kumihimo-0.11.3.json`](../../benchmarks/interaction/results/2026-12-27-rtx-a5000-kumihimo-0.11.3.json).

## 2026-12-27: prim tree and properties

**In short:** selecting and scrolling took 3 to 5 ms at the median, whether the tree had 1,000 or 100,000 rows. What reads the rows again grows with their number: with 100,000 prims below one expanded parent, expanding it took 0.16 s and any change on the stage 0.42 s.

Milliseconds from the input until the frame that shows its effect is submitted: p50, with p95 and p99 in parentheses, over 30 samples in three runs, or 9 for opening. With so few samples, p99 is the largest one.

| Step | 1,000 prims | 10,000 prims | 100,000 prims |
| --- | --- | --- | --- |
| Open the stage | 89.6 (107.1, 107.1) | 184.6 (196.9, 196.9) | 1296.7 (1351.0, 1351.0) |
| Expand the parent of all prims | 5.4 (7.3, 12.7) | 15.6 (19.4, 19.6) | 160.7 (173.0, 178.4) |
| Collapse it | 4.3 (5.4, 6.4) | 5.5 (6.3, 6.6) | 19.2 (21.0, 29.2) |
| Select a prim | 4.0 (5.6, 5.8) | 4.4 (6.1, 6.6) | 4.7 (6.4, 7.1) |
| Scroll the tree by one notch | 2.8 (3.5, 3.7) | 3.9 (4.5, 4.5) | 3.7 (4.1, 4.4) |
| Scroll it to its end | 3.9 (4.4, 4.5) | 4.1 (4.5, 4.5) | 4.1 (4.6, 4.9) |
| Set an attribute on the stage | 4.7 (5.8, 6.9) | 36.4 (40.5, 41.6) | 417.7 (476.4, 659.5) |
| Search, without a match | 3.8 (4.3, 4.5) | 6.3 (7.3, 7.8) | 36.5 (127.3, 133.3) |
| Search, with 1000 matches or more | 5.0 (6.6, 6.8) | 7.1 (8.2, 8.6) | 22.1 (28.4, 30.4) |
| End the search | 5.6 (6.3, 6.5) | 17.1 (19.4, 20.0) | 165.0 (187.9, 196.3) |
| Show 5,001 properties | 26.6 (29.1, 29.3) | 27.2 (29.3, 29.4) | 27.5 (28.8, 29.5) |
| Scroll them by one notch | 6.1 (7.6, 8.8) | 6.4 (7.9, 9.1) | 6.6 (8.6, 9.4) |
| Change the time, with one of them animated | 12.4 (13.8, 14.3) | 11.9 (13.6, 15.7) | 11.2 (14.0, 15.5) |

A frame without input took 0.7 to 0.9 ms at the median, with the tree collapsed or expanded.

**What the results do and do not show**

- Most of the time passes before the frame, while the command runs and the panels take the new state. The exceptions are opening, where the frame makes a new renderer and took 1.08 s of the 1.30 s at 100,000 prims, and a change on the stage, where it took 0.25 s of the 0.42 s. After a change, that frame also [measures the stage's bounds again](../architecture/stage-session.md#implemented-camera). How its time divides between that and Hydra was not measured.
- A change on the stage reads every row again, also when it cannot affect the tree, as here. This is the slowest step after opening, and matters once stages are edited or animated from outside. It was [improved since](#2026-12-27-changes-on-the-stage).
- A new value among 5,001 properties makes Kumihimo take in all rows again, reported as [kumihimo#662](https://github.com/animu-sphere/kumihimo/issues/662). Its share of the 9 to 10 ms before the frame was not separated here. It is fixed in 0.11.3, [measured above](#2026-12-27-properties-with-kumihimo-0113).
- Searching 100,000 prims without a match took 43 to 130 ms until the panels had their new state in the first run, and 25 to 45 ms in the other two. Why was not examined.

**Conditions**

| | |
| --- | --- |
| KumiUSD | The commit that adds this entry; Release, MSVC 19.40 (v143) |
| Others | OpenUSD 26.08 and Kumihimo 0.11.2 (`15d0950241bf3eff2394d033bac42f5d4200685d`); Storm |
| Machine | Ryzen 9 7950X, NVIDIA RTX A5000 with driver 597.16, Windows 11 Pro 10.0.26300 |
| Power | Balanced plan; clocks not fixed |
| Validation layers | Off |
| Window | 1280×720 without vsync |
| Scenes | From [`make_scene.py`](../../benchmarks/interaction/make_scene.py): one parent with 1,000, 10,000 or 100,000 empty prims, and a prim with 5,001 attributes. Nothing in them draws. SHA-256 `397ac7c05c2b49981a7b3c408116575e3b887de625a94a61c5c12306d820580c`, `9457870be21b4ace30ca0d374aa2897cb63415bcb5e670494b26414b6e40e9ca` and `a9a0fe7605fd3645aa2bdab6c9868dc4eed9728028a124ce0c375fbb73e7c558` |
| Sampling | In each run, two warmup samples, then 10 of each step, or 3 of opening. The runs of the scenes were interleaved |

**Correctness.** Every sample was checked for the state that its step leads to, such as the selection, the number of rows or matches, and the shown value. The image was not compared; the native tests do that on the fixture.

Input was sent to the window's own message handler, so the time that Windows takes to deliver it, and the time from submission until the screen shows the frame, are missing. Opening started from the command, without the menu and the dialog.

Not measured: transfers and waits, memory, deep hierarchies, stages with geometry, composition or payloads, production stages, usdview, Merlin and other machines.

**Reproduce** with `python benchmarks/interaction/run.py <empty directory>`, after [building](../guides/build.md#interaction-benchmark). The times of every sample are in [`2026-12-27-rtx-a5000.json`](../../benchmarks/interaction/results/2026-12-27-rtx-a5000.json).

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
| Others | OpenUSD 26.08, Hydra Merlin 0.18.4 (`c8d5a6d731669fad4d491f8c65b5ee30809999ef`) and Kumihimo 0.11.0 (`add3ffe8f46b06a983b1451595a55ebba5d9d81b`); usdview from the same OpenUSD SDK, with PySide6 6.8.3 |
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
