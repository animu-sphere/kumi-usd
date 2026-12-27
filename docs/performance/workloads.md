# Performance workloads

These are the workload categories to cover. The [baselines](baselines.md) cover animation and camera motion with two synthetic scenes, and operating the prim tree and the property list with a third. Two [published scenes](#published-scenes) cover camera motion with real content. Scenes for the others have not been selected; each needs a license that allows its use, a fixed source and a checksum.

| Workload | Exercises |
| --- | --- |
| Static scene | Presentation overhead; idle cost |
| Continuous camera motion | Steady-state frame time; input-to-present latency |
| Animation | Timeline playback; stage-to-renderer updates |
| Large meshes and many instances | Stage load, prim tree, renderer scaling |
| Many prims and properties | Prim tree, search and property list |
| 3D Gaussian splats | GPU-heavy rendering; the 3DGS plugins with Merlin |
| 4K output | Transfer bandwidth |
| Color only, and color with depth and ID | Cost of each AOV; on-demand readback |
| Continuous resize | Reallocation, retirement, in-flight resources |
| Hidden or minimized | Whether work stops when nothing is visible |
| Multiple viewports | Several products per frame. Only once supported |

Cover static, camera motion, 4K, AOV and resize workloads first, because they test the [first fast path](../architecture/gpu-presentation.md#acceptance-criteria-for-the-first-fast-path).

## Published scenes

They are not part of this repository. Download them from their source, and check them with the checksum that [the comparison](../guides/build.md#usdview-comparison) prints. It covers the relative paths and contents of all files that the scene uses, with line ends normalized.

| | Kitchen Set | Open Chess Set |
| --- | --- | --- |
| Why | Many small prims with references, payloads and variants; plain colors, some transparent | Few detailed meshes with MaterialX materials and textures, and point instancers |
| Source | [Pixar's download page](https://openusd.org/release/dl_kitchen_set.html); its `VERSION.txt` ends with 7/21/22 | [`usd-wg/assets`](https://github.com/usd-wg/assets/tree/92aa79e8a81ed05d89003b70df0e7daec7cb16b5/full_assets/OpenChessSet) at `92aa79e8a81ed05d89003b70df0e7daec7cb16b5` |
| Root layer | `Kitchen_set.usd`, without native instances | `chess_set.usda` |
| License | Pixar's own: personal, non-commercial testing of USD only, and no redistribution. Read its `LICENSE.txt` before use, and do not add the scene or images of it here | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), Academy Software Foundation |
| Contents | 2,745 prims, 1,788 meshes, 275,656 faces, 229 files | 407 prims, 21 meshes, 400,798 faces without the instances, 78 files |
| SHA-256 | `c137c7262b870244888515911829ea321abb90cc8339f7831daa0dbf9464f537` | `ec6922b0ad62037896d04aaf348af8954475eb5d1e4cef86d293b3a78fca0b7d` |

Neither has a camera, a light or animation. [`real_scene.py`](../../benchmarks/usdview_comparison/real_scene.py) writes a layer over each that adds a camera, which moves around the scene in 48 frames.

Both are small next to a production shot, so they say little about scaling.
