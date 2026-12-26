# OpenUSD plugins and renderers

## How plugins connect

KumiUSD uses OpenUSD's standard contracts: `PlugRegistry`, `SdfFileFormat`, schemas, `ArResolver` and Hydra renderer plugins. A plugin that works through them needs no knowledge of KumiUSD, and KumiUSD adds no dependency to it.

An adapter is added only when a plugin needs operations, diagnostics or runtime control that the standard contracts cannot express. Adapters are optional and live in `adapters/`.

## First integrations

Two candidates are planned first, because together they exercise the standard and native paths:

- [`hydra-merlin`](https://github.com/animu-sphere/hydra-merlin) renders meshes and Gaussian splats in one scene, and has the [presentation bridges](../architecture/gpu-presentation.md#what-exists-upstream) KumiUSD needs to study.
- [`usd-3dgs-plugins`](https://github.com/animu-sphere/usd-3dgs-plugins) opens PLY, SPZ, SOG and `.splat` files as USD layers containing the standard `ParticleField3DGaussianSplat`.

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
