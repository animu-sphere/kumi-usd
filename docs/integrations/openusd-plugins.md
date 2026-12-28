# OpenUSD plugins and renderers

## How plugins connect

KumiUSD uses OpenUSD's standard contracts: `PlugRegistry`, `SdfFileFormat`, schemas, `ArResolver` and Hydra renderer plugins. A plugin that works through them needs no knowledge of KumiUSD, and KumiUSD adds no dependency to it.

An adapter is added only when a plugin needs operations, diagnostics or runtime control that the standard contracts cannot express. Adapters are optional and live in `adapters/`.

## First integrations

Two candidates come first, because together they exercise a renderer and file formats through the standard contracts:

- [`hydra-merlin`](https://github.com/animu-sphere/hydra-merlin) renders meshes and Gaussian splats in one scene, and has the [presentation bridges](../architecture/gpu-presentation.md#what-exists-upstream) KumiUSD needs to study.
- [`usd-3dgs-plugins`](https://github.com/animu-sphere/usd-3dgs-plugins) opens PLY, SPZ, SOG and `.splat` files as USD layers containing the standard `ParticleField3DGaussianSplat`.

## Hydra Merlin

Merlin is loaded as an ordinary plugin, through `PlugRegistry` and standard Hydra. KumiUSD does not link it or use its native API ([decision](../architecture/gpu-presentation.md#decision-standard-hydra-only)). [Build and run](../guides/build.md#merlin) describes the setup, and the [support matrix](../reference/support-matrix.md) what was exercised.

KumiUSD sets Merlin's `merlin:toneMapping` to `none`, because its viewport expects linear color. Merlin's color output has 8 bits per channel and is linear, so dark tones have fewer steps than with Storm.

Found while integrating Merlin, and fixed since. KumiUSD now pins 0.18.7:

| Finding | Upstream | Fixed in |
| --- | --- | --- |
| `UsdPreviewSurface`'s `emissiveColor` was ignored without a diagnostic | [#223](https://github.com/animu-sphere/hydra-merlin/issues/223) | 0.18.4 |
| Transfer mode and counters could not be read through standard Hydra | [#224](https://github.com/animu-sphere/hydra-merlin/issues/224) | 0.18.4 |
| A still scene never converged when GPU copy was used | [#225](https://github.com/animu-sphere/hydra-merlin/issues/225) | 0.18.4 |
| The wait for its own rendering, and its GPU time, could not be read through standard Hydra | [#228](https://github.com/animu-sphere/hydra-merlin/issues/228) | 0.18.5 |
| Reading depth and IDs back, for a pick or a highlight, took 50 to 200 ms | [#231](https://github.com/animu-sphere/hydra-merlin/issues/231) | 0.18.6 |
| Normals were not offered as an AOV | [#233](https://github.com/animu-sphere/hydra-merlin/issues/233) | 0.18.7 |

Asked for, and open: normals that reach Hydra by a copy on the GPU ([#235](https://github.com/animu-sphere/hydra-merlin/issues/235)). 0.18.7 [reads them back](../architecture/gpu-presentation.md#outputs-other-than-color) in every frame that shows them.

When a material has both a universal and a MaterialX surface, Merlin uses the universal one.

## Candidates

Listing a project here is not a claim of support.

| Area | Projects |
| --- | --- |
| Assets | `usd-blender-plugins`, `usd-fbx-plugins`, `usd-gltf-plugins` |
| Capture | `usd-3dgs-plugins`, `usd-pointcloud-plugins` |
| Avatar and motion | `usd-vrm-plugins`, `usd-mmd-plugins`, `usd-avatar-runtime`, `usd-motion-plugins`, `motion-connectors` |
| Geospatial | `usd-geospatial-runtime`, `usd-roadnetwork-plugins`, `usd-raster-plugins`, `usd-vector-plugins` |
| Other | `usd-physics-plugins`, `usd-http-resolver`, `usd-stage-runner` |
| Renderers | `hydra-merlin`, `hydra-toon`, `hydra-lotus`, and standard or third-party OpenUSD renderers |

The projects are in the [animu-sphere organization](https://github.com/animu-sphere).

## Before claiming support

Check each project individually, in a stated configuration:

1. Its current API and implementation status.
2. ABI compatibility with the OpenUSD build in use.
3. Discovery and loading, including dependent libraries.
4. Its main workflow in KumiUSD, with a fixture that can be repeated.
5. Behavior when it is missing, incompatible or fails.

Then record the result in the [support matrix](../reference/support-matrix.md).
