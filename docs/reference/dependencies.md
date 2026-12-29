# Dependencies

The versions marked *in the build* are used together by the current build. [Build and run](../guides/build.md) describes the setup.

| Dependency | Role | Version |
| --- | --- | --- |
| C++ and CMake | Language and build | In the build: C++20, [CMake 3.28 or newer](#cmake-version), MSVC toolset v143 |
| [Kumihimo](https://github.com/animu-sphere/kumihimo) | UI runtime and Vulkan UI renderer | In the build: 0.11.11, built from source at the [pinned revision](#reference-revisions) |
| [OpenUSD](https://github.com/PixarAnimationStudios/OpenUSD) | Stage, composition, Hydra, plugins | In the build: 26.08, from the [SDK package below](#openusd-sdk), [adopted](#decision-openusd-2608-and-its-abi) |
| [Hydra Merlin](https://github.com/animu-sphere/hydra-merlin) | First renderer besides Storm, through [standard Hydra](../architecture/gpu-presentation.md#decision-standard-hydra-only) | Loaded at run time, optional: 0.18.10, built by [`tools/setup-merlin.ps1`](../../tools/setup-merlin.ps1) at the [pinned revision](#reference-revisions) |
| [Hydra Lotus](https://github.com/animu-sphere/hydra-lotus) | [Path tracer](../integrations/openusd-plugins.md#hydra-lotus), through standard Hydra | Loaded at run time, optional: 0.11.1, built by [`tools/setup-lotus.ps1`](../../tools/setup-lotus.ps1) at the [pinned revision](#reference-revisions) |
| [USD 3DGS plugins](https://github.com/animu-sphere/usd-3dgs-plugins) | [File formats for Gaussian splats](../integrations/openusd-plugins.md#usd-3dgs-plugins) | Loaded at run time, optional: 0.13.0, built by [`tools/setup-3dgs.ps1`](../../tools/setup-3dgs.ps1) at the [pinned revision](#reference-revisions) |
| [OpenStrata](https://github.com/animu-sphere/open-strata) | Fetches the OpenUSD SDK, and [combines KumiUSD with other components](../architecture/overview.md#decision-the-role-of-openstrata) | Tool only, not linked: `ost` 0.23.23 was used, and the [release workflow](../guides/release.md) pins it |
| Vulkan | Graphics API of the first host | In the build: SDK 1.4.350.0. HgiVulkan creates a Vulkan 1.3 instance |
| OpenGL | Named by the link interface of OpenUSD's `usdImagingGL` | From the Windows SDK. KumiUSD does not render with it |

## OpenUSD SDK

KumiUSD needs an OpenUSD built with Vulkan, that is, one with `hgiVulkan`. [`tools/setup-openusd.ps1`](../../tools/setup-openusd.ps1) fetches this one, by digest:

- OpenStrata runtime `cy2026`, profile `lookdev`, OpenUSD 26.08, Windows x64, MSVC v143, Python 3.13.14
- artifact `sha256:a5bf7f2aa5557e7028fbd6e9dee34505d3ebf475d8584ae4ea16a5ea182fafa7`

It was chosen because it also contains usdview, which the [comparison](../performance/baselines.md) needs. On 2026-12-29 it replaced `sha256:03c5a8ed…`, an earlier build of the same versions without the licenses. Its headers are identical, but the [baselines](../performance/baselines.md) were recorded with the earlier one, which Merlin's GPU capability workflow still uses. OpenStrata packages built for OpenGL only lack `hgiVulkan`, and the build rejects them.

### Decision: OpenUSD 26.08 and its ABI

KumiUSD adopts OpenUSD 26.08, and exactly the package above. The build accepts no other `PXR_VERSION`, and no compiler other than those of toolset v143 for x64.

**The ABI is that package's:** Windows x64, MSVC toolset v143, the Release runtime library, Python 3.13 and the package's own dependencies. A compiled plugin must be built against the same package to be expected to load. One built for another OpenUSD version or package is unsupported.

**Why 26.08.** `hgiVulkan`, Storm and Merlin's plugin load and render with it in the [validated configuration](support-matrix.md#window-with-a-usd-scene), and the [baselines](../performance/baselines.md) were recorded on it, with Merlin 0.18.4. Merlin 0.18.10 validates 26.05 and 26.08.

**Why not 26.11.1**, the newest release on 2026-12-27. Merlin does not list it as validated, and it was not built or run here. It would also not remove the [costs found](../architecture/gpu-presentation.md#costs-found-so-far) in 26.08: the sources that cause them, `hgiVulkan`'s device, instance and shader compiler, `HdRendererPlugin` and Hydra's task controller scene index, are identical in [v26.08](https://github.com/PixarAnimationStudios/OpenUSD/tree/v26.08/pxr/imaging) and [v26.11.1](https://github.com/PixarAnimationStudios/OpenUSD/tree/v26.11.1/pxr/imaging).

**Limits.** Storm is the only renderer in the OpenUSD package. Besides it, only Merlin and Lotus were tried. Of other compiled plugins, only the [file formats for Gaussian splats](../integrations/openusd-plugins.md#usd-3dgs-plugins) have been loaded, and no resolver. Built against the package, they load. So did their release binaries for another package of 26.08, in one trial, which does not make that supported. Binaries for 26.05 did not load.

Reconsider this when Merlin validates a newer version and a package with `hgiVulkan` exists for it, or when a needed plugin or fix requires one. Then move the pin, rerun the tests, record new baselines, and recheck the statements tied to the [reference revisions](#reference-revisions).

## CMake version

Kumihimo is declared with an option of `FetchContent_Declare`, `EXCLUDE_FROM_ALL`, that [came with CMake 3.28](https://cmake.org/cmake/help/latest/module/FetchContent.html). With 3.25.0, configuring failed, because the option kept Kumihimo from being fetched. With 3.28.0, KumiUSD was built without its tests on 2026-12-29. That version does not find the Visual C++ runtime of Visual Studio 2026, which the [package](../guides/build.md#package) needs. The other builds here were made with 4.4.3.

## Points to reconcile

- **Vulkan version.** Merlin requires Vulkan 1.4 on its own device, but uses a Vulkan 1.3 device borrowed from Hgi through its bridge. Kumihimo needs a device with Vulkan 1.1 or newer, and the 1.3 SDK or newer to build.
- **Shader compiler.** Kumihimo pins `slangc` 2026.8, and Merlin uses 2026.8.x. Vulkan SDK 1.4.350.0 contains 2026.8, which the build uses.
- **ABI.** OpenUSD, its plugins and KumiUSD must agree on compiler, runtime library, build configuration and dependencies. The OpenUSD SDK contains Release libraries only, so the build rejects Debug. Only Release has been built; RelWithDebInfo is accepted but untried. Merlin, Lotus and the USD 3DGS plugins, built with the same toolset against the same SDK, load and work in this combination.

## Reference revisions

The documentation describes upstream projects as read at these revisions. Implementations and benchmarks must also pin a commit or SDK version, because `main` moves.

| Project | Revision | Main sources |
| --- | --- | --- |
| Kumihimo | `7ff4f7da24aafb22bfb6212bddbc5664289e8f5b` | [Architecture](https://github.com/animu-sphere/kumihimo/blob/7ff4f7da24aafb22bfb6212bddbc5664289e8f5b/docs/architecture/overview.md), [rendering](https://github.com/animu-sphere/kumihimo/blob/7ff4f7da24aafb22bfb6212bddbc5664289e8f5b/docs/architecture/rendering.md), [external texture guide](https://github.com/animu-sphere/kumihimo/blob/7ff4f7da24aafb22bfb6212bddbc5664289e8f5b/docs/guides/external-texture.md), [Hierarchy / Inspector](https://github.com/animu-sphere/kumihimo/blob/7ff4f7da24aafb22bfb6212bddbc5664289e8f5b/docs/guides/inspector-hierarchy.md), [support matrix](https://github.com/animu-sphere/kumihimo/blob/7ff4f7da24aafb22bfb6212bddbc5664289e8f5b/docs/reference/support-matrix.md) |
| Hydra Merlin | `d0b7b983b4c9075f65dafc098084fdb6d1dde3f6` | [Hgi host presentation](https://github.com/animu-sphere/hydra-merlin/blob/d0b7b983b4c9075f65dafc098084fdb6d1dde3f6/docs/design/hgi-host-presentation.md), [support matrix](https://github.com/animu-sphere/hydra-merlin/blob/d0b7b983b4c9075f65dafc098084fdb6d1dde3f6/docs/reference/support-matrix.md) |
| Hydra Lotus | `aecac45c475130d2cc82111a1506dd9d9fbe718b` | [AOVs](https://github.com/animu-sphere/hydra-lotus/blob/aecac45c475130d2cc82111a1506dd9d9fbe718b/docs/reference/AOVS.md), [scene](https://github.com/animu-sphere/hydra-lotus/blob/aecac45c475130d2cc82111a1506dd9d9fbe718b/docs/reference/SCENE.md) |
| USD 3DGS plugins | `6af864a1e9d05b41744d6b23b2661271eb8e2e83` | [README](https://github.com/animu-sphere/usd-3dgs-plugins/blob/6af864a1e9d05b41744d6b23b2661271eb8e2e83/README.md) |
| OpenUSD | `v26.08` | [`hgiVulkan`](https://github.com/PixarAnimationStudios/OpenUSD/tree/v26.08/pxr/imaging/hgiVulkan), [`usdviewq`](https://github.com/PixarAnimationStudios/OpenUSD/tree/v26.08/pxr/usdImaging/usdviewq) |

When a pin moves, recheck the statements that rely on it, and the OpenUSD badge and the requirements in the [README](../../README.md).

## Licensing

KumiUSD is licensed under the [Apache License 2.0](../../LICENSE), as are Kumihimo, Merlin, Lotus and the USD 3DGS plugins.

The [package](../guides/build.md#package) distributes the following, and has the texts of these licenses in `licenses/`. They were checked on 2026-12-28, and again on 2026-12-29 when the SDK began to bring its own, by reading what each project declares, not by a lawyer.

| Part | License | Where the text comes from |
| --- | --- | --- |
| OpenUSD, with what it bundles, such as libavif, libaom and OpenEXR | Tomorrow Open Source Technology License 1.0, and those that its file lists | The SDK |
| OpenSubdiv, in OpenUSD and Merlin | Its own `LICENSE.txt` and `NOTICE.txt` | The SDK |
| oneTBB | Apache 2.0, and those in its `third-party-programs.txt` | The SDK |
| MaterialX | Apache 2.0, and those in its `THIRD-PARTY.md` | The SDK |
| shaderc, glslang, SPIRV-Tools and SPIRV-Headers, in `usd_hgiVulkan.dll` | Apache 2.0, and those in glslang's file and that of SPIRV-Headers | The SDK, whose SBOM records their revisions |
| Python, only `python313.dll` | Python Software Foundation License | The Python installation |
| Kumihimo, with stb_truetype and the fonts Inter and JetBrains Mono | Apache 2.0, MIT, and the SIL Open Font License 1.1 | Its source |
| Merlin, with an environment image of OpenUSD | Apache 2.0, and OpenUSD's | Its installation |
| Lotus, with an environment image of OpenUSD | Apache 2.0, and OpenUSD's | Its source, from which [`tools/setup-lotus.ps1`](../../tools/setup-lotus.ps1) copies them |
| USD 3DGS plugins, with tinyPLY, miniz, libwebp and Zstandard | Apache 2.0, and those in its notices | Its installation |
| Visual C++ runtime | Microsoft's terms for redistributable files of Visual Studio | Not a text to pass on. The package's `README.txt` names it |

When a part or its version changes, change [`packaging/`](../../packaging/CMakeLists.txt) and this table together.

Third-party material in this repository is credited in the [third-party notices](../../THIRD_PARTY_NOTICES.md).
