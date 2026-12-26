# GPU presentation

**Status:** intended design, except for the section marked as implemented. Storm and Merlin are connected, both through standard Hydra. Statements about upstream projects were read at the revisions pinned in [dependencies](../reference/dependencies.md#reference-revisions).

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

**Hydra Merlin** implements the CPU fallback and GPU copy through Hgi on Vulkan and Metal ([presentation policy](https://github.com/animu-sphere/hydra-merlin/blob/c8d5a6d731669fad4d491f8c65b5ee30809999ef/docs/design/hgi-host-presentation.md)). With a native bridge, ordinary frames avoid color readback and upload, and non-color AOVs are downloaded only when a CPU consumer asks for them.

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
| Kumihimo borrows the device created by HgiVulkan | One device for standard Hydra, Merlin's bridge and the UI | Relies on HgiVulkan-specific headers. KumiUSD and Hgi share one queue, so all submissions must come from one thread. It [works with Storm and Merlin](#implemented-a-usd-scene-in-a-window) |
| KumiUSD creates the device; Merlin and Kumihimo use it | Clear ownership; suits native direct sharing | Does not cover standard Hydra through HgiVulkan |
| Separate devices with external memory and semaphores | Keeps components independent | Most complex; only if the need is demonstrated |

Avoid depending on private Hgi implementation details. If an option needs them, record that as a cost in the decision.

## Implemented: a USD scene in a window

This is the part of the design that exists. It uses the first option above, to test it: OpenUSD creates `HgiVulkan`, Storm or Merlin renders with it through standard Hydra, and Kumihimo and the swapchain borrow its device.

| Part | Code |
| --- | --- |
| Creates the Hgi through OpenUSD's plugin registry, lends its device and collects OpenUSD's errors | [`Device`](../../adapters/rendering/hgi_vulkan/device.hpp) |
| Renders a stage with the chosen renderer plugin through `UsdImagingGLEngine`, from a scene camera or a free camera that frames the stage | [`SceneRenderer`](../../libs/hydra/scene_renderer.hpp) |
| Copies Hydra's color output on the GPU into an image the UI may sample | [`SampledImage`](../../adapters/rendering/hgi_vulkan/sampled_image.hpp) |
| Joins these, with one image per frame slot | [`Viewport`](../../apps/kumi-usd/viewport.hpp) |
| Reports the path and the frame times in the status bar | [`FrameReport`](../../apps/kumi-usd/frame_report.hpp) |
| Swapchain, frame slots, glyph upload, composition, capture, frame times | [`Presenter`](../../hosts/win32/presenter.hpp) |
| Window and pointer and focus input | [`Window`](../../hosts/win32/window.hpp) |

**Why it copies.** Storm draws every frame into the same texture, and Hgi destroys a replaced texture once *its own* command buffers have finished. Neither takes the UI's use of the image into account, so sampling Hydra's texture directly would break the lifetime rule above. The copy is recorded in one of Hgi's command buffers, which keeps the source alive until it completes.

- The copy also turns the image upright, because HgiVulkan [renders upside down on purpose](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hgiVulkan/graphicsCmds.cpp), and stores linear color as 8-bit sRGB. Hydra's own color correction is off. The image is opaque to the UI.
- Hgi queues its submissions. The copy flushes them, so rendering and the copy reach the shared queue before the UI pass of the same frame. All submissions come from the main thread.
- Two frames are in flight. A slot, and the viewport image that belongs to it, is reused only after the slot's fence signals, which covers every consumer of that image.
- Ordinary frames of KumiUSD itself wait for the slot's fence and the swapchain only. Merlin also waits on the CPU for its own rendering to complete in each frame. **Recreating the swapchain waits for the device to become idle.**
- KumiUSD reads nothing back and uploads no image, except when a capture is requested. Merlin reports its transfer mode, fallback reason and counters through Hydra's render statistics, which `SceneRenderer::statistics()` returns. KumiUSD counts its own copies and their bytes.
- With Merlin, color is copied twice on the GPU: by Merlin into a texture of the Hgi, then by KumiUSD into the slot's image. Merlin also copies depth, prim ID and instance ID in every frame, which nothing reads yet: OpenUSD 26.08 [adds them](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdx/taskControllerSceneIndex.cpp) for every renderer except Storm. That makes four copies of 4 bytes per pixel in Merlin and one in KumiUSD. They [stay for now](#decision-the-extra-copies-stay).
- The window draws only when something changed, the stage's time advances or the renderer has not converged, and nothing while minimized. Each drawn frame renders the scene again, even if only the UI changed.

The tests `native.storm_scene_window` and `native.merlin_scene_window` run with synchronization validation on a [fixture](../../tests/fixtures/flat_shapes.usda) whose pixels can be calculated. They compare captured pixels with the expected colors after animated frames, three resizes and a restore from minimized, check the free camera and that a still scene converges, and check that ordinary frames cause no capture readback, no wait for an idle device and one copy each by KumiUSD, and that each has its GPU times. With Merlin, the test also requires the `gpu-copy` mode without fallback, the expected number of copies and bytes, and no CPU upload, download or readback.

### What the status bar reports

The application shows the path that images take, with any fallback, and medians of the frames drawn since the last update, at most twice a second. An idle window is not woken to update them.

| Value | Meaning |
| --- | --- |
| CPU: Hydra | The whole call that renders through Hydra. It includes any wait inside the renderer, such as Merlin's for its own rendering, which Merlin [does not report separately](../integrations/openusd-plugins.md#hydra-merlin) |
| CPU waits | For the slot's fence; for the swapchain, in acquire and present; and for the device to become idle |
| GPU: scene span | From the start of the frame until the scene and its copy are done. It is not the renderer's GPU load, because it includes time in which the GPU waited for the CPU to submit |
| GPU: copy | KumiUSD's own copy only. Merlin's copies are inside the span |
| GPU: UI, wait | Compositing, and the wait for a free swapchain image before it |

GPU times come from timestamps on the shared queue, and a time that was not measured is shown as such. Storm reports no transfers, so its path says that they are not reported.

### Decision: the extra copies stay

M0 keeps both kinds of extra copy.

- **Color, copied twice.** KumiUSD's copy is what makes the lifetime rule hold for every renderer, and it also turns the image upright and encodes sRGB. Only sampling the renderer's own image under a lease would remove it, which is the open question of [direct sharing](../roadmap/current.md#decisions-to-make).
- **Depth and IDs, copied unread.** `UsdImagingGLEngine` offers no way to refuse them: OpenUSD 26.08 adds them whenever color is requested from a renderer other than Storm. Avoiding them would mean replacing the engine's task controller, for outputs that picking will need. usdview uses the same engine, so the M0 comparison is not skewed.

Reconsider this if a baseline shows that the copies matter. The cost of Merlin's copies has not been measured.

**Costs found so far**

- It depends on installed `hgiVulkan` headers: the command queue, its `Flush`, and the texture's image and tracked layout.
- `HGI_ENABLE_VULKAN=1` must be in the environment before the process starts. OpenUSD 26.08 [ignores the host's Hgi](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hd/rendererPlugin.cpp) when it checks whether a renderer is supported, and tests the platform's default instead, which on Windows is OpenGL. KumiUSD refuses to start without it.
- HgiVulkan 26.08 [targets SPIR-V 1.6](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hgiVulkan/shaderCompiler.cpp) but does not enable `maintenance4`, so Storm's compute shaders raise the validation error `VUID-RuntimeSpirv-LocalSizeId-06434`. The test ignores exactly this one.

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
