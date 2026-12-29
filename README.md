# KumiUSD

[![License](https://img.shields.io/badge/License-Apache%202.0-blue.svg)](LICENSE)
[![OpenUSD](https://img.shields.io/badge/OpenUSD-26.08-00599C.svg)](docs/reference/dependencies.md)
[![Platform](https://img.shields.io/badge/Platform-Windows%20x64-0078D4.svg)](docs/reference/support-matrix.md)

**A GPU-native, inspectable, agent-ready OpenUSD workbench powered by [Kumihimo](https://github.com/animu-sphere/kumihimo).**

![KumiUSD showing a chess set in front of a canal, with the white king selected: the prim tree on the left, the king's properties and composition arcs below, and the timeline and frame times at the bottom](docs/images/kumi-usd-chess-set.png)

*The [Open Chess Set](https://github.com/usd-wg/assets/tree/main/full_assets/OpenChessSet) in KumiUSD, rendered by [Hydra Merlin](https://github.com/animu-sphere/hydra-merlin), with a piece picked in the view. [Credits](THIRD_PARTY_NOTICES.md)*

KumiUSD reimplements the main workflows of OpenUSD's `usdview` as a native desktop application. It is also a real workload for Kumihimo, a UI runtime for C++: what the application needs and Kumihimo lacks is [reported and fixed upstream](docs/requirements/kumihimo-desktop.md).

## Why KumiUSD?

- **Frames stay on the GPU.** With Storm, and with Merlin's GPU copy, the image goes from the Hydra renderer to the window without passing through the CPU. The status bar says which path is in use and what it costs.
- **Look inside the stage.** See where a value comes from: properties, metadata, layer stack and composition arcs of whatever is selected.
- **Standard Hydra.** Storm, [Hydra Merlin](https://github.com/animu-sphere/hydra-merlin) and [Hydra Lotus](https://github.com/animu-sphere/hydra-lotus) are loaded as ordinary renderer plugins.
- **One set of commands.** The UI and the tests change the application only through structured commands. AI agents are to use the same ones. They [connect through MCP](docs/guides/agents.md) once a person allows it, within permissions that a person sets.

## Status

Early development, on Windows x64 with Vulkan only. You can:

- open, reopen and reload stages, load and unload payloads, and open a part of a stage;
- browse, search and select prims, and inspect their properties and composition;
- switch variants, for the session only;
- move the camera or look through the stage's own, pick in the view, and choose shading, purposes, lights and the renderer;
- play and scrub the timeline;
- save or copy the image in the view.

You cannot edit or save a stage yet. With Storm, the view [sometimes stays empty](docs/reports/2026-12-27-storm-blank-viewport.md) after a stage is opened. The [support matrix](docs/reference/support-matrix.md) says what was validated and how, and [usdview parity](docs/requirements/usdview-parity.md) compares the workflows.

## Quick start

To use KumiUSD without building it, download the zip of a [release](https://github.com/animu-sphere/kumi-usd/releases), unpack it and start `bin\kumi-usd.exe`.

To build it, you need Visual Studio with the v143 C++ tools, CMake 3.28 or newer, Ninja, Vulkan SDK 1.4.350.0, whose [Slang](https://github.com/shader-slang/slang) compiler builds the UI shaders, Python 3.13.14 x64 and the [OpenStrata](https://github.com/animu-sphere/open-strata) CLI, `ost`.

In PowerShell with the environment of an x64 v143 developer prompt, and `VULKAN_SDK` set to that version:

```powershell
git clone https://github.com/animu-sphere/kumi-usd.git
cd kumi-usd
tools/setup-openusd.ps1                # Once. Fetches OpenUSD.
cmake --preset windows-release
cmake --build --preset windows-release
cmake --build --preset windows-release --target run
```

This opens a small test scene. Open your own from the File menu. [Build and run](docs/guides/build.md) explains how to get the environment, what to do if Visual Studio is not in English, how to add Hydra Merlin, and how to run the tests.

## Architecture

```mermaid
flowchart TD
    UI["Kumihimo UI<br/>panels, view models"] -->|commands| WB["Workbench<br/>session, selection, time, camera"]
    Agent["AI agents (MCP)"] -->|commands| WB
    WB --> USD["OpenUSD<br/>stage, composition, plugins"]
    WB -->|view settings| Hydra["Hydra"]
    USD -->|scene| Hydra
    Hydra --> Storm["Storm"]
    Hydra --> Merlin["Hydra Merlin (optional)"]
    Storm -->|GPU image| Present["GPU presentation<br/>copy on the GPU, compose with the UI"]
    Merlin -->|GPU image| Present
    UI -->|UI drawing| Present
    Present --> Window["Win32 window, Vulkan swapchain"]
```

This shows responsibilities and the way of a frame, not link dependencies. The [architecture overview](docs/architecture/overview.md) has the boundaries, and [GPU presentation](docs/architecture/gpu-presentation.md) explains why everything shares the device that OpenUSD's HgiVulkan creates.

## Performance

On one machine with an RTX A5000, KumiUSD's median frame was 0.4 to 1.4 ms shorter than usdview's with the same renderer and graphics API, on two published scenes at two resolutions. That is one GPU and small scenes, and in an earlier synthetic case with Storm, usdview on OpenGL was faster. The [baselines](docs/performance/baselines.md) have all numbers, conditions, raw data and what was not measured.

## Learn more

- [Vision](docs/product/vision.md), [principles](docs/product/principles.md) and [non-goals](docs/product/non-goals.md)
- [Current work](docs/roadmap/current.md) and the [backlog](docs/roadmap/backlog.md)
- [Documentation index](docs/README.md), including which page owns each kind of information
- [Contributing](CONTRIBUTING.md)

Related projects:

- [Kumihimo](https://github.com/animu-sphere/kumihimo), the UI runtime
- [Hydra Merlin](https://github.com/animu-sphere/hydra-merlin), an optional Hydra renderer
- [Hydra Lotus](https://github.com/animu-sphere/hydra-lotus), an optional path tracer
- [OpenStrata](https://github.com/animu-sphere/open-strata), which provides the OpenUSD SDK
- [USD 3DGS plugins](https://github.com/animu-sphere/usd-3dgs-plugins) for Gaussian splats, optional and shown with Merlin

## License

KumiUSD is licensed under the [Apache License 2.0](LICENSE). The screenshot contains [third-party material](THIRD_PARTY_NOTICES.md); see also [licensing](docs/reference/dependencies.md#licensing).
