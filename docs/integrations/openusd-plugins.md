# OpenUSD plugins and renderers

## How plugins connect

KumiUSD uses OpenUSD's standard contracts: `PlugRegistry`, `SdfFileFormat`, schemas, `ArResolver` and Hydra renderer plugins. A plugin that works through them needs no knowledge of KumiUSD, and KumiUSD adds no dependency to it.

An adapter is added only when a plugin needs operations, diagnostics or runtime control that the standard contracts cannot express. Adapters are optional and live in `adapters/`.

## First integrations

Two candidates are planned first, because together they exercise the standard and native paths:

- [`hydra-merlin`](https://github.com/animu-sphere/hydra-merlin) renders meshes and Gaussian splats in one scene, and has the [presentation bridges](../architecture/gpu-presentation.md#what-exists-upstream) KumiUSD needs to study.
- [`usd-3dgs-plugins`](https://github.com/animu-sphere/usd-3dgs-plugins) opens PLY, SPZ, SOG and `.splat` files as USD layers containing the standard `ParticleField3DGaussianSplat`.

## Hydra Merlin

Merlin is loaded as an ordinary plugin, through `PlugRegistry` and standard Hydra. KumiUSD does not link it. [Build and run](../guides/build.md#merlin) describes the setup, and the [support matrix](../reference/support-matrix.md) what was exercised.

KumiUSD sets Merlin's `merlin:toneMapping` to `none`, because its viewport expects linear color. Merlin's color output has 8 bits per channel and is linear, so dark tones have fewer steps than with Storm.

Found while integrating, at the [pinned revision](../reference/dependencies.md#reference-revisions):

| Finding | Upstream | In KumiUSD |
| --- | --- | --- |
| `UsdPreviewSurface`'s `emissiveColor` is ignored without a diagnostic | [#223](https://github.com/animu-sphere/hydra-merlin/issues/223) | The test uses a [layer](../../tests/fixtures/flat_shapes_materialx.usda) with MaterialX emission |
| Transfer mode and counters cannot be read through standard Hydra | [#224](https://github.com/animu-sphere/hydra-merlin/issues/224) | Read from Merlin's regression log, by hand |
| A still scene never converges when GPU copy is used | [#225](https://github.com/animu-sphere/hydra-merlin/issues/225) | [`Viewport`](../../apps/kumi-usd/viewport.cpp) lets Hgi finish completed commands before each render |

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
