# Performance workloads

These are the workload categories to cover. The [baselines](baselines.md) cover animation and camera motion with two synthetic scenes, and operating the prim tree and the property list with a third. Two [published scenes](#published-scenes) cover camera motion with real content, and [a third](#moana-island-scene) the bounds of a large stage. Scenes for the others have not been selected; each needs a license that allows its use, a fixed source and a checksum.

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

A [test of people and agents](../architecture/automation.md#a-person-and-an-agent-on-the-same-scene) uses them too. Neither has a camera, a light or animation. [`real_scene.py`](../../benchmarks/usdview_comparison/real_scene.py) writes a layer over each that adds a camera, which moves around the scene in 48 frames.

Both are small next to a production shot, so they say little about scaling.

### Moana Island Scene

A production scene, for what grows with the size of a stage. It is not part of this repository either.

| | |
| --- | --- |
| Source | [Walt Disney Animation Studios](https://www.disneyanimation.com/resources/moana-island-scene/), the USD version 2.1 of June 2023; 17 GB unpacked |
| Root layer | `usd/island.usda` |
| License | Its own: research and software development only, including benchmarking. Redistribution must include the notice. The names of Disney may not be used to promote or endorse, and the scene and its output may only be called "Moana Island Scene". Read its `License.txt` before use, and do not add the scene here |
| Contents | 135,034 prims outside prototypes, 25 prototypes, 69 point instancers with 30.9 million instances counted once per prototype |
| SHA-256 | `ec16845cac752f606a0fe4e45979d90157443b681124741ed7a346e3d49b2266`, of the 467 layers without the textures, as the [bounds benchmark](../guides/build.md#bounds-benchmark) prints it |

OpenUSD 26.08 opens it without composition errors or missing files. **It cannot be used for rendering yet.** In one attempt on 2026-12-28, KumiUSD with Storm lost the Vulkan device after 79 s, with about 10.7 GB of GPU memory in use. With only `isKava` and `isBeach` it had not finished after 60 s. Shaders that read Ptex failed to compile in both. The cause was not examined, and usdview and Merlin were not tried. With `--unloaded` it opened and drew.
