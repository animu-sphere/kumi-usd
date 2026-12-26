# Dependencies

No dependency has been adopted in a build yet. The versions below are starting points for [M0](../roadmap/current.md), which must confirm that they work together.

| Dependency | Role | Starting point |
| --- | --- | --- |
| C++ and CMake | Language and build | C++20. CMake minimum to be decided; Merlin requires 3.24 |
| [Kumihimo](https://github.com/animu-sphere/kumihimo) | UI runtime and Vulkan UI renderer | 0.11.0 |
| [OpenUSD](https://github.com/PixarAnimationStudios/OpenUSD) | Stage, composition, Hydra, plugins | 26.05 or 26.08, the versions Merlin validates |
| [Hydra Merlin](https://github.com/animu-sphere/hydra-merlin) | First renderer for the native paths | 0.18.3. Optional at run time |
| Vulkan | Graphics API of the first host | See below |

## Points to reconcile

- **Vulkan version.** Merlin requires Vulkan 1.4 on its own device, but uses a Vulkan 1.3 device borrowed from Hgi through its bridge. Kumihimo needs a device with Vulkan 1.1 or newer, and the 1.3 SDK or newer to build.
- **Shader compiler.** Kumihimo pins `slangc` 2026.8, and Merlin uses 2026.8.x.
- **ABI.** OpenUSD, its plugins and KumiUSD must agree on compiler, runtime library, build configuration and dependencies. Merlin's OpenUSD SDK packages contain Release libraries only, so a Debug KumiUSD needs another arrangement.

## Reference revisions

The documentation describes upstream projects as read at these revisions. Implementations and benchmarks must also pin a commit or SDK version, because `main` moves.

| Project | Revision | Main sources |
| --- | --- | --- |
| Kumihimo | `add3ffe8f46b06a983b1451595a55ebba5d9d81b` | [Architecture](https://github.com/animu-sphere/kumihimo/blob/add3ffe8f46b06a983b1451595a55ebba5d9d81b/docs/architecture/overview.md), [rendering](https://github.com/animu-sphere/kumihimo/blob/add3ffe8f46b06a983b1451595a55ebba5d9d81b/docs/architecture/rendering.md), [external texture guide](https://github.com/animu-sphere/kumihimo/blob/add3ffe8f46b06a983b1451595a55ebba5d9d81b/docs/guides/external-texture.md), [Hierarchy / Inspector](https://github.com/animu-sphere/kumihimo/blob/add3ffe8f46b06a983b1451595a55ebba5d9d81b/docs/guides/inspector-hierarchy.md), [support matrix](https://github.com/animu-sphere/kumihimo/blob/add3ffe8f46b06a983b1451595a55ebba5d9d81b/docs/reference/support-matrix.md) |
| Hydra Merlin | `485317b80bc17845a81ad406edf831e4c30b830d` | [Hgi host presentation](https://github.com/animu-sphere/hydra-merlin/blob/485317b80bc17845a81ad406edf831e4c30b830d/docs/design/hgi-host-presentation.md), [support matrix](https://github.com/animu-sphere/hydra-merlin/blob/485317b80bc17845a81ad406edf831e4c30b830d/docs/reference/support-matrix.md) |
| USD 3DGS plugins | `6af864a1e9d05b41744d6b23b2661271eb8e2e83` | [README](https://github.com/animu-sphere/usd-3dgs-plugins/blob/6af864a1e9d05b41744d6b23b2661271eb8e2e83/README.md) |
| OpenUSD | `v26.05` | [`hgiVulkan`](https://github.com/PixarAnimationStudios/OpenUSD/tree/v26.05/pxr/imaging/hgiVulkan), [`usdviewq`](https://github.com/PixarAnimationStudios/OpenUSD/tree/v26.05/pxr/usdImaging/usdviewq) |

When a pin moves, recheck the statements that rely on it.

## Licensing

KumiUSD is licensed under the [Apache License 2.0](../../LICENSE), as are Kumihimo, Merlin and the USD 3DGS plugins. Before distributing a build, check the licenses and distribution terms of everything that ships with the application, including OpenUSD and its dependencies, fonts and icons.

Add `THIRD_PARTY_NOTICES.md` with the first third-party material.
