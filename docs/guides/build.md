# Build and run

KumiUSD builds on Windows x64 only. The exact versions and pins are in [dependencies](../reference/dependencies.md).

## Requirements

- Visual Studio with the C++ tools, including a v143 toolset
- CMake 3.28 or newer, and Ninja
- Vulkan SDK 1.4.350.0, which includes the pinned [Slang](https://github.com/shader-slang/slang) compiler, `slangc`
- Python 3.13.14 x64, which the OpenUSD SDK requires exactly
- The [OpenStrata](https://github.com/animu-sphere/open-strata) CLI, `ost`, to fetch the OpenUSD SDK

## Steps

Open an x64 developer prompt that selects the v143 toolset, for example with `vcvars64.bat -vcvars_ver=14.40`, and make sure `VULKAN_SDK` names version 1.4.350.0.

If Visual Studio is not in English, also run `chcp 65001` in the prompt before building. Otherwise the compiler can print its list of included headers in an encoding that Ninja does not recognize. Nothing reports this, but a later change to a header then does not rebuild the files that include it, and the program can crash. If you built without it, delete `build/windows-release` once.

Then:

```powershell
tools/setup-openusd.ps1                        # Once. Fetches OpenUSD into .ost/, apart from other runtimes.
cmake --preset windows-release                 # Also fetches the pinned Kumihimo source.
cmake --build --preset windows-release
cmake --build --preset windows-release --target run
```

The `run` target opens a test fixture. To open another stage, configure with `-DKUMIUSD_RUN_STAGE=<path>`, or start the program yourself:

```text
kumi-usd [--camera <prim path>] [--unloaded] [--mask <prim path>[,<prim path>...]] [--renderer <plugin ID>]
         [--trace <new file>] [--agent <name>] [<stage>]
kumi-usd --repeat <file from --trace> [--renderer <plugin ID>] <stage>
kumi-usd --version
```

Without a stage, a dialog asks for one. Without `--camera`, a free camera frames the whole stage. `--unloaded` leaves out payloads, and `--mask` all prims but these, their ancestors and their descendants ([loading](../architecture/stage-session.md#implemented-loading)). The File menu opens another stage, and reopens or reloads the current one from disk; the Edit menu loads and unloads the payloads of the selected prims ([menus and shortcuts](../architecture/commands.md#menus-and-shortcuts)). Space plays and stops, and Left and Right [step through the frames](../architecture/stage-session.md#implemented-timeline). `--agent` [lets agents connect](agents.md) from the start. `--trace` records the commands of the session, and `--repeat` [repeats them](../architecture/automation.md#implemented-command-trace). Click to [select in the view](../architecture/stage-session.md#implemented-picking), and move the camera with [Alt and the mouse](../architecture/stage-session.md#implemented-camera). The menus over the viewport choose [how it shows the stage](../architecture/stage-session.md#implemented-display). The default renderer is Storm, `HdStormRendererPlugin`, and the Renderer menu [switches to others](../architecture/stage-session.md#implemented-renderer-controls). The `run` target sets up the environment. Git Bash rewrites arguments that start with `/`, such as prim paths, unless `MSYS_NO_PATHCONV=1` is set. To start `kumi-usd.exe` another way, first add the SDK's `bin` and `lib` directories and the Python directory to `PATH`.

After fetching OpenUSD again because its pin moved, build once with `--clean-first`, and clean the builds of Merlin, Lotus and the USD 3DGS plugins under `build/` too. All files of the SDK have the same old date, so Ninja does not notice that they changed.

To build against a local Kumihimo checkout, configure with `-DFETCHCONTENT_SOURCE_DIR_KUMIHIMO=<path>`.

## Merlin

[Hydra Merlin](../integrations/openusd-plugins.md#hydra-merlin) is optional. From the same developer prompt, after fetching OpenUSD:

```powershell
tools/setup-merlin.ps1                         # Builds the pinned Merlin into install/hydra-merlin.
cmake --preset windows-release -DKUMIUSD_RUN_RENDERER=HdMerlinRendererPlugin
cmake --build --preset windows-release --target run
```

To start `kumi-usd.exe` another way, also add `install/hydra-merlin/lib/usd/hdMerlin/resources` to `PXR_PLUGINPATH_NAME`, and pass `--renderer HdMerlinRendererPlugin`.

## Lotus

[Hydra Lotus](../integrations/openusd-plugins.md#hydra-lotus), a path tracer, is optional too, and is set up in the same way:

```powershell
tools/setup-lotus.ps1                          # Builds the pinned Lotus into install/hydra-lotus.
cmake --preset windows-release -DKUMIUSD_RUN_RENDERER=HdLotusRendererPlugin
cmake --build --preset windows-release --target run
```

Its plugin directory is `install/hydra-lotus/lib/usd/hdLotus/resources`.

## Gaussian splats

The [USD 3DGS plugins](../integrations/openusd-plugins.md#usd-3dgs-plugins) are optional too. They open `.ply`, `.spz`, `.sog` and `.splat` files, and need Merlin to show them, because Storm does not draw splats. From the same developer prompt, after fetching OpenUSD:

```powershell
tools/setup-3dgs.ps1                           # Builds the pinned plugins into install/usd-3dgs-plugins.
cmake --preset windows-release -DKUMIUSD_RUN_RENDERER=HdMerlinRendererPlugin -DKUMIUSD_RUN_STAGE=<file.ply>
cmake --build --preset windows-release --target run
```

To start `kumi-usd.exe` another way, also add the four directories in `install/usd-3dgs-plugins/plugin/resources` to `PXR_PLUGINPATH_NAME`, separated by semicolons.

## Package

After installing Merlin, Lotus and the USD 3DGS plugins as above:

```powershell
cmake --build --preset windows-release --target package      # Writes dist/KumiUSD-<version>-windows-x64.zip.
python packaging/check.py <empty directory>                  # With the Python listed above. Opens windows.
```

The zip has KumiUSD, the OpenUSD SDK's libraries, Merlin, Lotus, the plugins and the Visual C++ runtime, and [their licenses](../reference/dependencies.md#licensing). It runs from any directory. Its `REVISION.txt` names the commit, with `-dirty` if there were other changes. [`check.py`](../../packaging/check.py) starts it as if on another computer, and compares its images with those of the build. Packages for others are made by the [release workflow](release.md).

## OpenStrata component

To [start KumiUSD from another project](../integrations/openusd-plugins.md#start-kumiusd-from-another-project), pack it as an OpenStrata component. From the same developer prompt, after fetching OpenUSD:

```powershell
$env:OST_HOME = "$PWD/.ost"                    # The store that has the OpenUSD SDK.
ost build
ost package
ost artifact import (Get-ChildItem dist/kumi-usd -Recurse -Filter manifest.json)   # Prints the digest.
```

This builds in a directory of its own under `build/`. To pack Merlin and the USD 3DGS plugins for the same runtime, run these in a checkout of each at the [pinned revision](../reference/dependencies.md#reference-revisions), with the same `OST_HOME`, and import the results in the same way:

```powershell
ost build --profile lookdev --intent hydra-usd            # Merlin
ost package --profile lookdev --intent hydra-usd

foreach ($format in 'ply', 'spz', 'sog', 'splat') {       # USD 3DGS plugins
    ost plugin build plugins/gaussian-$format --profile lookdev
}
ost plugin package --workspace --product --profile lookdev   # The product is in dist/products.
```

## Tests

```powershell
ctest --preset windows-release
```

`workbench`, `inspection`, `automation`, `agent` and `ui` need no window or GPU; run them alone with `ctest --preset windows-release-headless`. Add `-j 4` to the command above to run all tests at the same time. The [CI workflow](../../.github/workflows/ci.yml) builds pull requests and runs these five, unless only documentation, `VERSION` and `openstrata.toml` change. It has no GPU, so run the native tests yourself.

To build without any tests, configure with `-DBUILD_TESTING=OFF`.

`native.storm_scene_window`, `native.merlin_scene_window`, `native.lotus_scene_window`, `native.renderer_controls` and `native.gaussian_splats` open a window, so they need a desktop session, a Vulkan 1.3 device and the Khronos validation layer. They fail, rather than skip, when validation is not active. They ignore the mouse and keyboard, so the desktop can be used meanwhile. The Storm test fails now and then because of a [known defect](../reports/2026-12-27-storm-blank-viewport.md). `native.renderer_controls` uses a small renderer that is built with the tests, and the first two switch to it and back. The tests of Merlin and of Lotus are listed as disabled if that renderer was not installed when CMake configured, and the test with splats if Merlin or the USD 3DGS plugins were not.

### Published scenes

The [published scenes](../performance/workloads.md#published-scenes) are not in the repository, so CTest does not run this. Download one or both, and run with the Python listed above:

```powershell
python tests/scenes/run.py <empty directory> --kitchen <Kitchen_set.usd> --chess <chess_set.usda>   # Add --validation for the validation layer.
```

It checks the scenes' checksums, and takes about a minute for both, with Storm and Merlin. The directory then holds the traces, an image after each step, and the size and time of the agent's replies. [What it compares](../architecture/automation.md#a-person-and-an-agent-on-the-same-scene) is described with the agents. With Storm it fails now and then because of a [known defect](../reports/2026-12-28-storm-wrong-lighting.md), which its images show. The images of the Kitchen Set fall under its license, so do not publish them.

## usdview comparison

With Merlin installed and the build finished, run this with the Python listed above, and leave the desktop alone for about ten minutes:

```powershell
python benchmarks/usdview_comparison/run.py <empty directory>   # Add --quick to try the setup first.
```

It measures usdview and KumiUSD in turn, and prints the tables. To measure the [published scenes](../performance/workloads.md#published-scenes) instead, which takes about as long, download them and add `--kitchen <Kitchen_set.usd>`, `--chess <chess_set.usda>` or both. `kumi-usd --benchmark <output.json>` is the part that measures KumiUSD; start `kumi-usd --help` to see its options. Record results in the [baselines](../performance/baselines.md).

## Interaction benchmark

After building, run this with the same Python and leave the desktop alone for about two minutes:

```powershell
python benchmarks/interaction/run.py <empty directory>
```

It operates the prim tree and the property list on stages with up to 100,000 prims, by `kumi-usd --interaction-benchmark <output.json>`, and prints the tables.

## Bounds benchmark

After building, run this with the same Python. It opens no window:

```powershell
python benchmarks/bounds/run.py <empty directory>   # Add --island <island.usda> for a production scene.
```

It measures the bounds of a stage after changes of prims, by `bounds_benchmark`, checks them against those of the whole stage, and prints the tables. With the [Moana Island Scene](../performance/workloads.md#moana-island-scene) it takes several minutes. `--checksum` identifies that scene.

## Picking benchmark

With Merlin installed and the build finished, run this with the same Python and leave the desktop alone for about a minute and a half:

```powershell
python benchmarks/picking/run.py <empty directory>
```

It picks in the view and highlights a prim with Storm and Merlin, by `kumi-usd --pick-benchmark <output.json>`, and prints the tables.

## Format

Format C++ with the clang-format version in [.clang-format-version](../../.clang-format-version), using the repository's [.clang-format](../../.clang-format). Format `.kumihimo` views with `kumihimo_view format --write <file>`; the build makes that program under `build/windows-release/_deps/kumihimo-build`.
