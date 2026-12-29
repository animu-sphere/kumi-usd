# OpenUSD plugins and renderers

## How plugins connect

KumiUSD uses OpenUSD's standard contracts: `PlugRegistry`, `SdfFileFormat`, schemas, `ArResolver` and Hydra renderer plugins. A plugin that works through them needs no knowledge of KumiUSD, and KumiUSD adds no dependency to it.

An adapter is added only when a plugin needs operations, diagnostics or runtime control that the standard contracts cannot express. Adapters are optional and live in `adapters/`.

## First integrations

Two came first, because together they exercise a renderer and file formats through the standard contracts:

- [`hydra-merlin`](https://github.com/animu-sphere/hydra-merlin) renders meshes and Gaussian splats in one scene, and has the [presentation bridges](../architecture/gpu-presentation.md#what-exists-upstream) KumiUSD needs to study.
- [`usd-3dgs-plugins`](https://github.com/animu-sphere/usd-3dgs-plugins) opens PLY, SPZ, SOG and `.splat` files as USD layers containing the standard `ParticleField3DGaussianSplat`.

## Hydra Merlin

Merlin is loaded as an ordinary plugin, through `PlugRegistry` and standard Hydra. KumiUSD does not link it or use its native API ([decision](../architecture/gpu-presentation.md#decision-standard-hydra-only)). [Build and run](../guides/build.md#merlin) describes the setup, and the [support matrix](../reference/support-matrix.md) what was exercised.

KumiUSD sets Merlin's `merlin:toneMapping` to `none`, because its viewport expects linear color, and turns `merlin:gaussianSrgbRadiance` on for [the colors of splats](#usd-3dgs-plugins). Merlin's color output has 8 bits per channel and is linear, so dark tones have fewer steps than with Storm.

Found while integrating Merlin, and fixed since. KumiUSD now pins 0.18.10:

| Finding | Upstream | Fixed in |
| --- | --- | --- |
| `UsdPreviewSurface`'s `emissiveColor` was ignored without a diagnostic | [#223](https://github.com/animu-sphere/hydra-merlin/issues/223) | 0.18.4 |
| Transfer mode and counters could not be read through standard Hydra | [#224](https://github.com/animu-sphere/hydra-merlin/issues/224) | 0.18.4 |
| A still scene never converged when GPU copy was used | [#225](https://github.com/animu-sphere/hydra-merlin/issues/225) | 0.18.4 |
| The wait for its own rendering, and its GPU time, could not be read through standard Hydra | [#228](https://github.com/animu-sphere/hydra-merlin/issues/228) | 0.18.5 |
| Reading depth and IDs back, for a pick or a highlight, took 50 to 200 ms | [#231](https://github.com/animu-sphere/hydra-merlin/issues/231) | 0.18.6 |
| Normals were not offered as an AOV | [#233](https://github.com/animu-sphere/hydra-merlin/issues/233) | 0.18.7 |
| Normals were read back to the CPU in every frame that showed them | [#235](https://github.com/animu-sphere/hydra-merlin/issues/235) | 0.18.8 |
| Trained splats looked washed out, with no way to correct them | [#237](https://github.com/animu-sphere/hydra-merlin/issues/237) | 0.18.9, by [a setting](#usd-3dgs-plugins) that KumiUSD turns on |
| `Sphere`, `Cube` and the other implicit shapes were not drawn, without a diagnostic | [#239](https://github.com/animu-sphere/hydra-merlin/issues/239) | 0.18.10 |

When a material has both a universal and a MaterialX surface, Merlin uses the universal one.

## Hydra Lotus

[`hydra-lotus`](https://github.com/animu-sphere/hydra-lotus) is a path tracer. It is loaded like Merlin, without code for it in KumiUSD. [Build and run](../guides/build.md#lotus) describes the setup, and the [support matrix](../reference/support-matrix.md#renderers-and-plugins) what was exercised. The [package](../reference/support-matrix.md#package) contains it since 0.2.0.

The image gathers one sample per pixel in each frame and rests after 64, so it is grainy at first. Any change starts it again, so while time passes each frame has one sample. The Hydra Settings of the Renderer menu have the number of samples.

KumiUSD pins 0.11.1, which also draws `Sphere`, `Cube` and the other implicit shapes. Earlier versions left them out without a diagnostic ([hydra-lotus#174](https://github.com/animu-sphere/hydra-lotus/issues/174)).

Known limits:

- **Picking.** A click in the view selects nothing, because Lotus [does not identify prims](https://github.com/animu-sphere/hydra-lotus/blob/aecac45c475130d2cc82111a1506dd9d9fbe718b/docs/reference/AOVS.md#channels) in its image. Select them in the tree.
- **Background.** A stage without lights [gets an image of a beach](https://github.com/animu-sphere/hydra-lotus/blob/aecac45c475130d2cc82111a1506dd9d9fbe718b/docs/reference/SCENE.md) around it, which lights it and is the background. Hide it with the Lights menu, where the switch for the dome's visibility applies to it too.
- **CPU.** Lotus renders on a Vulkan device of its own, and [hands its images over through the CPU](https://github.com/animu-sphere/hydra-lotus/blob/aecac45c475130d2cc82111a1506dd9d9fbe718b/docs/reference/AOVS.md#storage-and-binding). The status bar says that it does not report its transfers.
- **Validation layer.** Lotus [turns it on](https://github.com/animu-sphere/hydra-lotus/issues/176) wherever a Vulkan SDK has installed it, which makes it slower. To prevent this, set `VK_LOADER_LAYERS_DISABLE=VK_LAYER_KHRONOS_validation`. [`check.py`](../../packaging/check.py) does so, and can stop once this is fixed.

## USD 3DGS plugins

Four file format plugins, one each for PLY, SPZ, SOG and `.splat`. KumiUSD does not link them. A splat file opens as a stage or is referenced by one, and becomes a prim of the type `ParticleField3DGaussianSplat`, which Merlin draws among meshes. [Build and run](../guides/build.md#gaussian-splats) describes the setup, and the [support matrix](../reference/support-matrix.md#gaussian-splats) what was exercised.

| Situation | What happens |
| --- | --- |
| Storm is the renderer | It draws nothing for the splats, and neither OpenUSD nor KumiUSD says so. The rest of the scene is drawn. The tree, the properties and the framing do not depend on the renderer |
| A plugin is missing | The rest of a stage opens, with a warning that names the file and says that its format cannot be determined. A splat file by itself does not open, and the stage before it stays |
| A plugin was built for OpenUSD 26.05 | The same, and the message also names the plugin that failed to load. |
| A PLY file holds a mesh, or a file is damaged | It does not open, and the message has the plugin's reason with its code, such as `GSPLY-E001` |

Known limits:

- **Colors.** Training usually fits splats to sRGB images, but the OpenUSD schema does not say which color space it means, and Merlin by itself takes their colors as linear, which makes captures look washed out. KumiUSD therefore starts Merlin with **Gaussian sRGB radiance** on, which [decodes them](https://github.com/animu-sphere/hydra-merlin/blob/d0b7b983b4c9075f65dafc098084fdb6d1dde3f6/docs/design/gaussian-rendering.md#radiance-color-space). It applies to all splats in the view, and leaves meshes as they are. Splats whose colors are linear look too dark with it: turn it off in the Hydra Settings of the Renderer menu.
- **Highlight.** Selected splats are [not highlighted](../reports/2026-12-28-openusd-defects.md#selected-gaussian-splats-are-not-highlighted), because of OpenUSD.
- **Hints.** OpenUSD 26.08 does not deliver a splat's hints for projection and sorting to a renderer. Merlin says so for each prim on the standard error stream, and uses `perspective` and `zDepth`.
- **`.json`.** The SOG plugin also claims this extension, for unpacked SOG files, so the file dialog lists it.

## Start KumiUSD from another project

A renderer or plugin repository can open its assets in KumiUSD without building against it, with an OpenStrata [Formation](https://github.com/animu-sphere/open-strata/blob/v0.23.23/docs/guides/compose-a-formation.md). [This is its role](../architecture/overview.md#decision-the-role-of-openstrata). [Pack the components](../guides/build.md#openstrata-component), and name them in a `formation.toml`:

```toml
schema = "openstrata.formation/v1alpha1"

[formation]
name = "splats-in-kumi-usd"

[runtime]  # The OpenUSD SDK of KumiUSD
artifact = "sha256:a5bf7f2aa5557e7028fbd6e9dee34505d3ebf475d8584ae4ea16a5ea182fafa7"

[[components]]
id = "kumi-usd"
kind = "tool"  # Needs OpenStrata 0.23.22 or newer
artifact = "sha256:<digest>"

[[components]]
id = "merlin"
kind = "renderer"
artifact = "sha256:<digest>"

[[components]]
id = "usd-3dgs-plugins"
kind = "plugin"
artifact = "sha256:<digest>"

[command]
program = "kumi-usd"
args = ["--renderer", "HdMerlinRendererPlugin", "scene.ply"]
```

```powershell
ost formation lock
ost formation run
ost formation run -- kumi-usd other.usda   # Another command with the same components
```

A component that was built for another runtime is refused before KumiUSD starts, with the two digests. Python 3.13 must be installed, because the runtime does not contain it.

## Candidates

Listing a project here is not a claim of support.

| Area | Projects |
| --- | --- |
| Assets | `usd-blender-plugins`, `usd-fbx-plugins`, `usd-gltf-plugins` |
| Capture | `usd-3dgs-plugins`, `usd-pointcloud-plugins` |
| Avatar and motion | `usd-vrm-plugins`, `usd-mmd-plugins`, `usd-avatar-runtime`, `usd-motion-plugins`, `motion-connectors` |
| Geospatial | `usd-geospatial-runtime`, `usd-roadnetwork-plugins`, `usd-raster-plugins`, `usd-vector-plugins` |
| Other | `usd-physics-plugins`, `usd-http-resolver`, `usd-stage-runner` |
| Renderers | `hydra-merlin`, `hydra-lotus`, `hydra-toon`, and standard or third-party OpenUSD renderers |

The projects are in the [animu-sphere organization](https://github.com/animu-sphere).

## Before claiming support

Check each project individually, in a stated configuration:

1. Its current API and implementation status.
2. ABI compatibility with the OpenUSD build in use.
3. Discovery and loading, including dependent libraries.
4. Its main workflow in KumiUSD, with a fixture that can be repeated.
5. Behavior when it is missing, incompatible or fails.

Then record the result in the [support matrix](../reference/support-matrix.md).
