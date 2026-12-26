# Support matrix

This page is the answer to "what works now?". Plans are in the [roadmap](../roadmap/current.md).

| Status | Meaning |
| --- | --- |
| Validated | Implemented, and exercised in the stated configuration with linked evidence |
| Implemented | The code exists, but the stated configuration has not been exercised |
| Unvalidated | Intended or possible. Not implemented or tried; no claim is made |
| Out of scope | Not planned |

KumiUSD opens a USD stage from the command line and shows it, rendered by Storm, inside a Kumihimo UI. It can play the stage's time range. There is no camera control, prim tree or other way to inspect the stage yet.

## Platforms

| Configuration | Status | Notes |
| --- | --- | --- |
| Windows x64, Vulkan | Validated for one window with a USD scene | Provisional first target. See [below](#window-with-a-usd-scene) |
| macOS, Metal | Unvalidated | Considered later |
| Linux, Vulkan | Unvalidated | Considered later |

## Window with a USD scene

[What is implemented](../architecture/gpu-presentation.md#implemented-a-usd-scene-in-a-window) was exercised by the test `native.storm_scene_window` on 2026-12-26:

| | |
| --- | --- |
| GPU and driver | NVIDIA RTX A5000, 597.16 |
| OS | Windows 11 Pro 10.0.26300 |
| Build | Release, MSVC 19.40 (v143), with the [pinned dependencies](dependencies.md) |
| Validation layers | 1.3.290 and 1.4.350, with synchronization validation; no errors except [one known in HgiVulkan](../architecture/gpu-presentation.md#implemented-a-usd-scene-in-a-window) |
| Scene | A [fixture](../../tests/fixtures/flat_shapes.usda) with three flat emissive meshes, one animated |
| Display scale | 100% |

A lit scene with Z up was also viewed by eye, not compared with a reference.

Not exercised: production or large scenes, textures, transparency, the stage's own lights, other GPUs, other display scales, moving between monitors, several windows, HDR, device loss, IME and text input. Resizing was driven by the test, not by dragging the window's edge.

## Presentation paths

| Path | Status |
| --- | --- |
| Standard Hydra | Validated with Storm for color, in the configuration above. Its image reaches the UI by a copy on the GPU |
| CPU fallback | Unvalidated |
| Native GPU copy | Unvalidated |
| Direct shared resource | Unvalidated. Not supported until its [conditions](../architecture/gpu-presentation.md#transfer-paths) are verified |
| External interop | Unvalidated |

## Renderers and plugins

Storm is Validated in the configuration above. All others are Unvalidated. The candidates, and what must be checked before claiming support, are in [OpenUSD plugins and renderers](../integrations/openusd-plugins.md).

usdview workflows are tracked in [usdview parity](../requirements/usdview-parity.md).
