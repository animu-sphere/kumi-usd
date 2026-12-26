# Support matrix

This page is the answer to "what works now?". Plans are in the [roadmap](../roadmap/current.md).

| Status | Meaning |
| --- | --- |
| Validated | Implemented, and exercised in the stated configuration with linked evidence |
| Implemented | The code exists, but the stated configuration has not been exercised |
| Unvalidated | Intended or possible. Not implemented or tried; no claim is made |
| Out of scope | Not planned |

KumiUSD cannot open a USD stage or run a Hydra renderer yet. What exists is a window that shows a GPU test pattern inside a Kumihimo UI.

## Platforms

| Configuration | Status | Notes |
| --- | --- | --- |
| Windows x64, Vulkan | Validated for one window with an external texture | Provisional first target. See [below](#window-with-an-external-texture) |
| macOS, Metal | Unvalidated | Considered later |
| Linux, Vulkan | Unvalidated | Considered later |

## Window with an external texture

[What is implemented](../architecture/gpu-presentation.md#implemented-external-texture-in-a-window) was exercised by the test `native.external_texture_window` on 2026-12-26:

| | |
| --- | --- |
| GPU and driver | NVIDIA RTX A5000, 597.16 |
| OS | Windows 11 Pro 10.0.26300 |
| Build | Release, MSVC 19.40 (v143), with the [pinned dependencies](dependencies.md) |
| Validation layers | 1.3.290 and 1.4.350, with synchronization validation; no errors |
| Display scale | 100% |

Not exercised: other GPUs, other display scales, moving between monitors, several windows, HDR, device loss, IME and text input. Resizing was driven by the test, not by dragging the window's edge.

## Presentation paths

None of these is connected to a renderer yet.

| Path | Status |
| --- | --- |
| Standard Hydra | Unvalidated |
| CPU fallback | Unvalidated |
| Native GPU copy | Unvalidated |
| Direct shared resource | Unvalidated. Not supported until its [conditions](../architecture/gpu-presentation.md#transfer-paths) are verified |
| External interop | Unvalidated |

## Renderers and plugins

All are Unvalidated. The candidates, and what must be checked before claiming support, are in [OpenUSD plugins and renderers](../integrations/openusd-plugins.md).

usdview workflows are tracked in [usdview parity](../requirements/usdview-parity.md).
