# GPU presentation

**Status:** intended design, except for the section marked as implemented. No renderer is connected yet. Statements about upstream projects were read at the revisions pinned in [dependencies](../reference/dependencies.md#reference-revisions).

## Core invariants

- The standard Hydra path and the CPU fallback always remain available.
- The selected path, transferred bytes and any fallback reason are observable. Performance never degrades silently.
- Renderer completion is not consumer completion. A resource is reused or destroyed only after its last consumer has finished.
- Ordinary frames do not wait for a device or queue to become idle.

## Problem

In some combinations of Hydra renderer and host, an image rendered on the GPU is read back to a CPU `HdRenderBuffer`, then uploaded to the GPU again for compositing. This costs bandwidth, and its synchronization can also reduce the overlap between CPU, GPU and successive frames.

Not every usdview configuration has this problem. Comparisons must include the GPU paths that already exist.

```text
CPU fallback:
GPU render → GPU readback → CPU RenderBuffer → GPU upload → composite → present

GPU copy:
GPU render → GPU-local copy → composite → present

Direct sharing (target):
GPU render → leased GPU image → Kumihimo composition → present
```

For scale, an uncompressed RGBA8 color buffer at 3840×2160 and 60 FPS is about 1.99 GB/s in each direction, or 3.98 GB/s for the round trip. This is calculated, not measured. Depth and ID AOVs, synchronization and memory placement change the real cost.

## What exists upstream

**Hydra Merlin** implements the CPU fallback and GPU copy through Hgi on Vulkan and Metal ([presentation policy](https://github.com/animu-sphere/hydra-merlin/blob/485317b80bc17845a81ad406edf831e4c30b830d/docs/design/hgi-host-presentation.md)). With a native bridge, ordinary frames avoid color readback and upload, and non-color AOVs are downloaded only when a CPU consumer asks for them.

Merlin rejects direct sharing with Hgi on its validated OpenUSD 26.05 and 26.08 packages, because public Hgi can neither import a renderer-owned texture nor report when the host has finished using it. This finding covers those packages, not every OpenUSD version. It also concerns handing an image *to Hgi*. Whether an image can go from Merlin's native API straight to Kumihimo, without Hgi, is a separate question that has not been tested.

**Kumihimo** already places externally rendered images in its layout ([external textures](https://github.com/animu-sphere/kumihimo/blob/add3ffe8f46b06a983b1451595a55ebba5d9d81b/docs/architecture/rendering.md#implemented-external-textures)). `ExternalTextureView`, `external_texture_requests`, `Runtime::bind_external_textures` and `ImageHandle` cover placement, requested size, binding, coordinate mapping and overlays, and its tests include a Vulkan producer. KumiUSD therefore starts from this API and does not build its own. Integration with Hydra or Merlin handles, synchronization and lifetimes is untested.

## Constraints to satisfy

These upstream facts shape the design:

- Kumihimo's Vulkan renderer borrows the host's device and requires images from that same device, in `SHADER_READ_ONLY_OPTIMAL` ([boundary](https://github.com/animu-sphere/kumihimo/blob/add3ffe8f46b06a983b1451595a55ebba5d9d81b/docs/architecture/rendering.md#implemented-vulkan-primitive-boundary)). Importing memory or semaphores is left to the host.
- OpenUSD's `HgiVulkan` creates its own Vulkan instance and device, and does not accept one from the host. It enables the surface and swapchain extensions where available and creates one queue, from a graphics family that can present (checked in the 26.05 and 26.08 sources). Merlin's Hgi bridge borrows that device.
- Merlin's native `Renderer` also accepts a borrowed device, through `BorrowedVulkanContext`, and lends its images through `AcquireAovImage` and `ReleaseAovImage`. KumiUSD has not tried either.
- An image made through standard Hydra on Vulkan is therefore on Hgi's device. Kumihimo can sample it directly only if it uses that device too.
- Native handles cannot be shared between two logical devices, even on the same physical GPU.

This makes device ownership the first question for the [presentation spike](../roadmap/current.md). The candidates are:

| Option | Benefit | Risk to check |
| --- | --- | --- |
| Kumihimo borrows the device created by HgiVulkan | One device for standard Hydra, Merlin's bridge and the UI | Relies on HgiVulkan-specific headers. KumiUSD and Hgi share one queue, so all submissions must come from one thread. Presentation [works](#implemented-external-texture-in-a-window); use alongside Hydra's own submissions is untested |
| KumiUSD creates the device; Merlin and Kumihimo use it | Clear ownership; suits native direct sharing | Does not cover standard Hydra through HgiVulkan |
| Separate devices with external memory and semaphores | Keeps components independent | Most complex; only if the need is demonstrated |

Avoid depending on private Hgi implementation details. If an option needs them, record that as a cost in the decision.

## Implemented: external texture in a window

This is the part of the design that exists. It uses the first option above, to test it: OpenUSD creates `HgiVulkan`, and Kumihimo, the swapchain and the producer borrow its device. A test pattern drawn on the GPU stands in for the renderer.

| Part | Code |
| --- | --- |
| Creates the Hgi through OpenUSD's plugin registry and lends its device | [`adapters/rendering/hgi_vulkan`](../../adapters/rendering/hgi_vulkan/device.hpp) |
| Swapchain, frame slots, glyph upload, composition, capture | [`Presenter`](../../hosts/win32/presenter.hpp) |
| Window and pointer and focus input | [`Window`](../../hosts/win32/window.hpp) |
| Stand-in producer, with one image per frame slot | [`TestPattern`](../../apps/kumi-usd/test_pattern.hpp) |

- Two frames are in flight. A slot, and the producer image that belongs to it, is reused only after the slot's fence signals, which covers every consumer of that image.
- The producer records before the UI pass in the same submission batch, and leaves its image in `SHADER_READ_ONLY_OPTIMAL`. A render pass dependency makes it visible to the UI's fragment shader.
- Ordinary frames wait for the slot's fence and the swapchain only. **Recreating the swapchain waits for the device to become idle.**
- Nothing is read back, except when a capture is requested.
- The window draws only when something changed, and nothing while minimized.

The test `native.external_texture_window` runs with synchronization validation. It compares captured pixels with the pattern after steady frames, three resizes and a restore from minimized, and checks that ordinary frames cause no readback.

## Transfer paths

| Path | Policy |
| --- | --- |
| Standard Hydra | Uses standard Hydra, Hgi and RenderBuffer. Compatibility with existing plugins comes first |
| Native GPU copy | Copies on the GPU when conditions such as a shared device are met |
| Direct shared resource | Samples the renderer's image under a lease. Adopted only once public contracts, safety and benefit are verified |
| External interop | Considered only if a need such as multiple devices is demonstrated |
| CPU fallback | Kept for compatibility, reference images and unsupported configurations |

A fast path may use Merlin's native API or an extension of its Hydra adapter, but is never imposed on other renderers.

## Resource contract

This is the information a presentation path must carry. It is a design outline, not an API.

- **Product:** color, depth or ID; extent, format, color space, alpha convention, sample count; frame and resize generation.
- **Device:** backend; physical and logical device identity; queue and queue family; usage; layout and access state.
- **Lifetime:** resource lease, producer completion, consumer completion, safe retirement or reuse.
- **Diagnostics:** capabilities, selected mode, bytes transferred, CPU and GPU wait time, fallback reason.

```text
producer renders → producer completion → consumer samples / composites
                 → consumer completion → retirement or reuse
```

The API, device, queue and ownership are checked before a path is selected, and the required barriers and synchronization are defined for it. The lifetime rules also hold during resize, while hidden, with several frames in flight, on shutdown and after failure.

## Acceptance criteria for the first fast path

- In supported configurations, ordinary frames perform zero color CPU readbacks and uploads, confirmed by counters.
- Whether GPU copy or direct sharing is in use, and CPU and GPU waits, are reported.
- Ordinary frames require no device-wide or queue-wide idle wait.
- Images, depth and IDs match the reference path in meaning, within defined tolerances.
- Resize, shutdown, in-flight resources and unsupported configurations are handled safely.
- usdview's own GPU copy path is part of the comparison, and improvements, regressions and lack of difference are all recorded.

Measurement rules are in the [methodology](../performance/methodology.md).
