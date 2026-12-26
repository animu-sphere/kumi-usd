# Build and run

KumiUSD builds on Windows x64 only. The exact versions and pins are in [dependencies](../reference/dependencies.md).

## Requirements

- Visual Studio with the C++ tools, including a v143 toolset
- CMake 3.25 or newer, and Ninja
- Vulkan SDK 1.4.350.0, which includes the pinned `slangc`
- Python 3.13.14 x64, which the OpenUSD SDK requires exactly
- The [OpenStrata](https://github.com/animu-sphere/open-strata) CLI, `ost`, to fetch the OpenUSD SDK

## Steps

Open an x64 developer prompt that selects the v143 toolset, for example with `vcvars64.bat -vcvars_ver=14.40`, and make sure `VULKAN_SDK` names version 1.4.350.0. Then:

```powershell
tools/setup-openusd.ps1                        # Once. Fetches OpenUSD into .ost/, apart from other runtimes.
cmake --preset windows-release                 # Also fetches the pinned Kumihimo source.
cmake --build --preset windows-release
cmake --build --preset windows-release --target run
```

The `run` target opens a test fixture. To open another stage, configure with `-DKUMIUSD_RUN_STAGE=<path>`, or start the program yourself:

```text
kumi-usd [--camera <prim path>] <stage>
```

Without `--camera`, a free camera frames the whole stage. The `run` target sets up the environment. To start `kumi-usd.exe` another way, first add the SDK's `bin` and `lib` directories and the Python directory to `PATH`, and set `HGI_ENABLE_VULKAN=1` ([why](../architecture/gpu-presentation.md#implemented-a-usd-scene-in-a-window)).

To build against a local Kumihimo checkout, configure with `-DFETCHCONTENT_SOURCE_DIR_KUMIHIMO=<path>`.

## Tests

```powershell
ctest --preset windows-release
```

`native.storm_scene_window` opens a window, so it needs a desktop session, a Vulkan 1.3 device and the Khronos validation layer. It fails, rather than skips, when validation is not active.

## Format

Format C++ with the clang-format version in [.clang-format-version](../../.clang-format-version), using the repository's [.clang-format](../../.clang-format).
