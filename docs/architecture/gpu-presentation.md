# GPU presentation

**Status:** intended design, except for the section marked as implemented. Storm, Merlin and [Lotus](../integrations/openusd-plugins.md#hydra-lotus) are connected, all through standard Hydra. What this page says about renderers was found with Storm and Merlin. Statements about upstream projects were read at the revisions pinned in [dependencies](../reference/dependencies.md#reference-revisions).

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

**Hydra Merlin** implements the CPU fallback and GPU copy through Hgi on Vulkan and Metal ([presentation policy](https://github.com/animu-sphere/hydra-merlin/blob/7a692d474000cdeabbf2fe150b2148b3940ab766/docs/design/hgi-host-presentation.md)). With a native bridge, ordinary frames avoid color readback and upload, and non-color AOVs are downloaded only when a CPU consumer asks for them.

Merlin rejects direct sharing with Hgi on its validated OpenUSD 26.05 and 26.08 packages, because public Hgi can neither import a renderer-owned texture nor report when the host has finished using it. This finding covers those packages, not every OpenUSD version. It also concerns handing an image *to Hgi*. An image can go from Merlin's native API straight to Kumihimo, without Hgi, but [not through Merlin's Hydra plugin](#decision-no-direct-sharing-in-m0).

**Kumihimo** already places externally rendered images in its layout ([external textures](https://github.com/animu-sphere/kumihimo/blob/7ff4f7da24aafb22bfb6212bddbc5664289e8f5b/docs/architecture/rendering.md#implemented-external-textures)). `ExternalTextureView`, `external_texture_requests`, `Runtime::bind_external_textures` and `ImageHandle` cover placement, requested size, binding, coordinate mapping and overlays, and its tests include a Vulkan producer. KumiUSD therefore starts from this API and does not build its own. KumiUSD [binds images from Hydra this way](#implemented-a-usd-scene-in-a-window).

## Constraints to satisfy

These upstream facts shape the design:

- Kumihimo's Vulkan renderer borrows the host's device and requires images from that same device, in `SHADER_READ_ONLY_OPTIMAL` ([boundary](https://github.com/animu-sphere/kumihimo/blob/7ff4f7da24aafb22bfb6212bddbc5664289e8f5b/docs/architecture/rendering.md#implemented-vulkan-primitive-boundary)). Importing memory or semaphores is left to the host.
- OpenUSD's `HgiVulkan` creates its own Vulkan instance and device, and does not accept one from the host. It enables the surface and swapchain extensions where available and creates one queue, from a graphics family that can present (checked in the 26.05 and 26.08 sources). Merlin's Hgi bridge borrows that device.
- Merlin's native `Renderer` also accepts a borrowed device, through `BorrowedVulkanContext`, and lends its images through `AcquireAovImage` and `ReleaseAovImage`. Both [work on HgiVulkan's device](#decision-no-direct-sharing-in-m0).
- An image made through standard Hydra on Vulkan is therefore on Hgi's device. Kumihimo can sample it directly only if it uses that device too.
- Native handles cannot be shared between two logical devices, even on the same physical GPU.

**Decision: Kumihimo and KumiUSD borrow the device that HgiVulkan creates.** It is the only option that keeps standard Hydra, Merlin and the UI on one device, and direct sharing does not need another owner. The options were:

| Option | Benefit | Risk to check |
| --- | --- | --- |
| Kumihimo borrows the device created by HgiVulkan | One device for standard Hydra, Merlin's bridge and the UI | Relies on HgiVulkan-specific headers. KumiUSD and Hgi share one queue, so all submissions must come from one thread. It [works with Storm and Merlin](#implemented-a-usd-scene-in-a-window). **Chosen** |
| KumiUSD creates the device; Merlin and Kumihimo use it | Clear ownership; suits native direct sharing | Does not cover standard Hydra through HgiVulkan |
| Separate devices with external memory and semaphores | Keeps components independent | Most complex; only if the need is demonstrated |

Avoid depending on private Hgi implementation details. If an option needs them, record that as a cost in the decision.

## Implemented: a USD scene in a window

This is the part of the design that exists. It uses the chosen option above: OpenUSD creates `HgiVulkan`, Storm or Merlin renders with it through standard Hydra, and Kumihimo and the swapchain borrow its device.

| Part | Code |
| --- | --- |
| Creates the Hgi through OpenUSD's plugin registry, lends its device and collects OpenUSD's errors | [`Device`](../../adapters/rendering/hgi_vulkan/device.hpp) |
| Renders a stage with the chosen renderer plugin through `UsdImagingGLEngine`, from the [session's camera](stage-session.md#implemented-camera) | [`SceneRenderer`](../../libs/hydra/scene_renderer.hpp) |
| Copies the output that Hydra shows on the GPU into an image the UI may sample | [`SampledImage`](../../adapters/rendering/hgi_vulkan/sampled_image.hpp) |
| Joins these, with one image per frame slot | [`Viewport`](../../apps/kumi-usd/viewport.hpp) |
| Reports the path and the frame times in the status bar and the heads-up display | [`FrameReport`](../../apps/kumi-usd/frame_report.hpp) |
| Swapchain, frame slots, glyph upload, composition, capture, frame times | [`Presenter`](../../hosts/win32/presenter.hpp) |
| Writes an image as PNG or JPEG, or puts it on the clipboard | [`save_image` and `copy_image`](../../hosts/win32/image_output.hpp) |
| Window, and pointer, wheel, key and text input | [`Window`](../../hosts/win32/window.hpp) |

**Why it copies.** Storm draws every frame into the same texture, and Hgi destroys a replaced texture once *its own* command buffers have finished. Neither takes the UI's use of the image into account, so sampling Hydra's texture directly would break the lifetime rule above. The copy is recorded in one of Hgi's command buffers, which keeps the source alive until it completes.

- The copy also turns the image upright, because HgiVulkan [renders upside down on purpose](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hgiVulkan/graphicsCmds.cpp), and stores linear color as 8-bit sRGB. Other outputs [keep their values](#outputs-other-than-color). Hydra's own color correction is off. The image is opaque to the UI.
- Text decides the height of the menu bars, so the view can start and end within a pixel, while the image has whole ones. Kumihimo [draws it unstretched](https://github.com/animu-sphere/kumihimo/blob/7ff4f7da24aafb22bfb6212bddbc5664289e8f5b/docs/guides/external-texture.md#one-texel-on-one-pixel). Every pixel on the screen is then one of the image, and the last row or column can be missing. Saved images are complete.
- Hgi queues its submissions. The copy flushes them, so rendering and the copy reach the shared queue before the UI pass of the same frame. All submissions come from the main thread.
- Two frames are in flight. A slot, and the viewport image that belongs to it, is reused only after the slot's fence signals, which covers every consumer of that image.
- Ordinary frames of KumiUSD itself wait for the slot's fence and the swapchain only. Merlin also waits on the CPU for its own rendering to complete in each frame. Recreating the swapchain waits for the device to become idle, which [stays](#decision-resize-keeps-waiting-for-an-idle-device).
- KumiUSD reads nothing back and uploads no image, except for a capture, for an image that a person saves or copies, and, through OpenUSD, for [picking and highlighting](#decision-picking-reads-the-gpu-on-demand) and while [the depth is shown](#outputs-other-than-color). Merlin reports its transfer mode, fallback reason, counters and times through Hydra's render statistics, which `SceneRenderer::statistics()` returns. KumiUSD counts its own copies and their bytes.
- With Merlin, color is copied twice on the GPU: by Merlin into a texture of the Hgi, then by KumiUSD into the slot's image. Merlin also copies depth, prim ID and instance ID in every frame, which only picking and highlighting read: OpenUSD 26.08 [adds them](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdx/taskControllerSceneIndex.cpp) for every renderer except Storm. That makes four copies of 4 bytes per pixel in Merlin and one in KumiUSD. They [stay for now](#decision-the-extra-copies-stay).
- **A saved or copied image is the slot's image,** read back through Hgi, so it has the viewport's size in pixels and the colors on screen, without the UI. That waits for the GPU and happens only on request. A barrier over all memory comes first: the UI may still sample the image, and Hgi reuses one staging buffer for each texture. Without the barrier, the validation layer 1.3.290 reported a hazard between two reads.
- Another stage gets a new instance of the renderer. The old one goes at once, also while frames are in flight: those sample the slots' own images, and Hgi keeps what its commands use.
- [Another renderer](stage-session.md#implemented-renderer-controls) starts on the same Hgi before the old one goes, so that the old one can go on if it fails. The GPU does not hold the scene twice, because OpenUSD's engine [reads the stage only when it first draws](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/usdImaging/usdImagingGL/engine.cpp). Until the new one has drawn, there is nothing to pick or to save, and no figure of the old one is shown as its own.
- The window draws only when something changed, the stage's time advances or the renderer has not converged, and nothing while minimized. Each drawn frame renders the scene again, even if only the UI changed.

The tests `native.storm_scene_window` and `native.merlin_scene_window` run with synchronization validation on a [fixture](../../tests/fixtures/flat_shapes.usda) whose pixels can be calculated. They compare captured pixels with the expected colors after animated frames, three resizes and a restore from minimized, check the free camera and moving it, that every pixel of the view shows its own pixel of the image at several heights of the panes, that a change on the stage and another stage are shown and that a still scene converges, and check that ordinary frames cause no capture readback, no wait for an idle device and one copy each by KumiUSD, and that each has its GPU times. With Merlin, the test also requires the `gpu-copy` mode without fallback, the expected number of copies and bytes, and no CPU upload, download or readback, also while the normals are shown, and that Merlin's times belong to the right frame and fit inside KumiUSD's.

### Outputs other than color

The view can show [another output of the renderer](stage-session.md#implemented-renderer-controls). OpenUSD 26.08's [`HdxVisualizeAovTask`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdx/visualizeAovTask.cpp) turns it into colors on the GPU, and KumiUSD copies the result like color, with these differences and a workaround:

- **The values are not encoded as sRGB.** OpenUSD's [color correction](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdx/colorCorrectionTask.cpp) leaves these outputs alone, so usdview shows them as they are too.
- **Depth is read back in every frame that shows it.** The task finds the nearest and farthest depth on the CPU. With Merlin 0.18.7 such a frame took about 25 ms at 1280×720 and 107 ms at 2560×1440 on the flat scene, instead of 1 ms with color.
- **Merlin's normals stay on the GPU,** since 0.18.8 decodes them there. A frame that shows them takes as long as one with color: about 1.3 and 1.4 ms on the flat scene at 1280×720 and 2560×1440, and 7.5 and 8.1 ms on the spheres. The IDs are not read back either.
- **The IDs are rendered once before the first other output.** The task [keeps the sampler that it made first](../reports/2026-12-28-openusd-defects.md#hdxvisualizeaovtask-filters-integer-ids-after-it-has-shown-depth), and one made for depth is not valid for IDs.

These times, with the depth's from Merlin 0.18.7 and the normals' from 0.18.8, are medians of two runs of 200 frames on 2026-12-28, on the machine and scenes of the [picking baseline](../performance/baselines.md#2026-12-28-picking), by a temporary change of the benchmark. The raw data was not kept, so they are no baseline. Storm was not measured.

The native tests ignore two reports of the validation layers here, and nothing else:

- The layer 1.3.290 reports `SYNC-HAZARD-WRITE-AFTER-WRITE` between two readbacks of the depth into the same buffer. OpenUSD waits for each on the CPU, and the layer 1.4.350 reports nothing.
- With Storm, the layer 1.4.350 reports a write after write on the depth image, and 1.3.290 does not. This one is a [fault in HgiVulkan](../reports/2026-12-28-openusd-defects.md#hgivulkan-does-not-wait-for-a-resolved-depth-image). No wrong pixels were seen from it.

### What the status bar reports

The application shows the path that images take, with any fallback, and medians of the frames drawn since the last update, at most twice a second. An idle window is not woken to update them.

| Value | Meaning |
| --- | --- |
| CPU: Hydra | The whole call that renders through Hydra. It includes any wait inside the renderer |
| CPU: renderer's wait | The part of that call in which the renderer waited for its own rendering to complete, as Merlin reports it |
| CPU waits | For the slot's fence; for the swapchain, in acquire and present; and for the device to become idle |
| GPU: scene span | From the start of the frame until the scene and its copy are done. It is not the renderer's GPU load, because it includes time in which the GPU waited for the CPU to submit |
| GPU: renderer | The renderer's own work, as Merlin reports it. It leaves out Merlin's copies to the Hgi, which are submitted separately and are inside the span |
| GPU: copy | KumiUSD's own copy only |
| GPU: UI, wait | Compositing, and the wait for a free swapchain image before it |

GPU times come from timestamps on the shared queue, and a time that was not measured is shown as such. Storm reports neither transfers nor times of its own, so they are shown as not reported and not measured.

### What the heads-up display measures

The [heads-up display](stage-session.md#implemented-heads-up-display) names the renderer, its Hgi and the size of the image in pixels, and shows these figures. They cover the same frames as the status bar and are updated with it. A figure that was not measured, or that the renderer does not report, is shown as such.

| Figure | Meaning |
| --- | --- |
| Render (CPU) | The status bar's *CPU: Hydra*, a median. usdview times its whole paint call instead and also gives its inverse as FPS. KumiUSD gives none, because this is not the rate of the frames |
| Playback | The mean time from one frame to the next while the stage plays, and its inverse, the rate at which frames are handed to the screen. Waits are included. It leaves out intervals with a dialog or the opening of a stage in them |
| GPU scene span, GPU renderer | As in the status bar |
| GPU memory | What the renderer reports under OpenUSD's names `gpuMemoryUsed`, `primvar`, `topology`, `drawingShader` and `textureMemory` |
| Samples done | What a progressive renderer reports as `numCompletedSamples` |

**The status bar keeps the path, the waits and the other GPU times,** which explain a figure of the heads-up display. The size moved from a caption of its own into the heads-up display.

**What the renderers report** through standard Hydra:

| | Storm in OpenUSD 26.08 | Merlin 0.18.8 |
| --- | --- | --- |
| GPU time of its own | No | Yes |
| GPU memory | Yes. [`GetRenderStats`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdSt/renderDelegate.cpp) adds the textures to a total that [already has them](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdSt/resourceRegistry.cpp). KumiUSD takes them off once; usdview shows the higher total | No |
| Samples done | No | No |
| Primitives drawn | No | No |

usdview counts primitives with an OpenGL query. KumiUSD shows no such figure, because no renderer here reports one and the query does not apply to Vulkan.

The heads-up display adds no readback and no wait to ordinary frames, which the native tests confirm by counters. Its texts change at most twice a second while nothing else does.

### Decision: the extra copies stay

M0 keeps both kinds of extra copy.

- **Color, copied twice.** KumiUSD's copy is what makes the lifetime rule hold for every renderer, and it also turns the image upright and encodes sRGB. Only sampling the renderer's own image under a lease would remove it, which M0 [does not adopt](#decision-no-direct-sharing-in-m0).
- **Depth and IDs, mostly copied unread.** `UsdImagingGLEngine` offers no way to refuse them: OpenUSD 26.08 adds them whenever color is requested from a renderer other than Storm. Avoiding them would mean replacing the engine's task controller, for outputs that [picking](#decision-picking-reads-the-gpu-on-demand) needs. usdview uses the same engine, so the M0 comparison is not skewed.

Reconsider this if a baseline shows that the copies matter. The cost of Merlin's copies has not been measured.

### Decision: picking reads the GPU on demand

A pick asks `UsdImagingGLEngine::TestIntersection` what the last image shows at one point, and waits for the answer. This is standard Hydra, so it works with every renderer, and it is what usdview does. Frames in which nothing is picked or highlighted read nothing back.

| Renderer | How OpenUSD 26.08 answers | Median at 1280×720 and 2560×1440 |
| --- | --- | --- |
| Storm | [`HdxPickTask`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdx/pickTask.cpp) draws the surroundings of the point again, with IDs, into a small image and reads that back. The cost follows the scene, not the viewport | 3.3 and 3.3 ms on a flat scene, 12.7 and 13.2 ms on 2048 spheres |
| Merlin, and others | [`HdxPickFromRenderBufferTask`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdx/pickFromRenderBufferTask.cpp) reads the depth and IDs of the whole last image back. The cost follows the viewport, not the scene | 1.1 and 4.0 ms on both scenes |

The baselines have the conditions, for [Storm](../performance/baselines.md#2026-12-28-picking) and for [Merlin](../performance/baselines.md#2026-12-28-kumihimo-0115-and-merlin-0186). The information about the prim under the pointer is read at most once in each turn of the main loop, and only after the pointer or the stage changed; Merlin downloads an image once at most, so further picks in a still image are quick.

**Merlin reads back through a buffer of its own** since 0.18.6 ([hydra-merlin#231](https://github.com/animu-sphere/hydra-merlin/issues/231)). Before, it downloaded through Hgi, and a pick took 48 and 213 ms: HgiVulkan 26.08 reads back into the [staging buffer that it uploads from](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hgiVulkan/buffer.cpp), which it allocates for sequential writes only, and the CPU reads such memory slowly. Another renderer that downloads through Hgi can meet the same cost.

**Highlighting.** The selected prims are highlighted in half transparent yellow, as in usdview. Storm does it while drawing. For the others, [`HdxColorizeSelectionTask`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdx/colorizeSelectionTask.cpp) reads the IDs back and uploads an image for every frame that has a highlight. With Merlin such a frame took 12 and 47 ms on the flat scene, and 21 and 77 ms on the spheres, instead of 1 and 8 ms without a highlight. [Most of it](../performance/baselines.md#2026-12-28-kumihimo-0115-and-merlin-0186) is that task's own loop over all pixels on the CPU. So nothing is highlighted while time passes, as in usdview by default, and with a renderer other than Storm also not while the camera moves.

- The highlight is always enabled in the render parameters, and only the selection changes. In 26.08 the task above never highlights anything if its first image was drawn with the highlight disabled.
- The engine highlights only the prims that it knows below a selected one, so the selection is given to it again after each change of the stage, once it has taken in the change.
- OpenUSD 26.08 ignores the index of a selected point instance and highlights the whole instancer, also in usdview.
- OpenUSD 26.08 does not highlight [Gaussian splats](../reports/2026-12-28-openusd-defects.md#selected-gaussian-splats-are-not-highlighted). They can be picked.
- With Storm, the validation layer 1.3.290 reports `SYNC-HAZARD-WRITE-AFTER-WRITE` when the buffer of the selection grows. HgiVulkan waits for the first copy with a timeline semaphore before it submits the second, and the layer 1.4.350 reports nothing. The native tests ignore exactly this report.
- With renderers other than Storm, the native test can fail now and then with `VUID-VkGraphicsPipelineCreateInfo-layout-07987` for `OutlineFragment`; one of 22 runs with Merlin did, and one of 5 since the test also switches the renderer. From the source of OpenUSD 26.08: `HdxColorizeSelectionTask` [never initializes `texelSize`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdx/colorizeSelectionTask.h) and sets the shader's constants only if it changes. A new task that finds the right value left in its memory never sets them. This was not confirmed by a debugger, and the test does not ignore it.

Reconsider this if picking is needed in every frame, or if the renderer offers a readback of a region.

### Decision: no direct sharing in M0

Direct sharing works in principle, but no public interface offers it for a USD scene, and what it would save is small. M0 keeps GPU copy.

**It works at the level of Vulkan.** In an experiment that is not part of the repository, Merlin 0.18.4's native `Renderer` drew one triangle on HgiVulkan's device, and Kumihimo sampled the leased color image without any copy. It ran for 183 frames at three window sizes, with synchronization validation and no errors. One frame at each size was compared with Merlin's own readback, and every pixel matched within one 8-bit step. Leaving out the layout barrier did raise errors. The conditions were met as follows:

| Condition | Finding |
| --- | --- |
| Device and queue | The same as HgiVulkan's, through `BorrowedVulkanContext` |
| Format and usage | `R8G8B8A8_UNORM`, linear, with sampled usage |
| Layout | Lent in `TRANSFER_SRC_OPTIMAL`. The host adds a barrier to `SHADER_READ_ONLY_OPTIMAL` |
| Lease and consumer completion | The lease is held until the slot's fence signals. Merlin's three frame contexts are enough for two frames in flight |
| Resize | A new size gets new images while leases on the old ones are held |

**A USD scene cannot use it.** Merlin's Hydra plugin takes the lease itself, copies the image into a texture of the Hgi and returns the lease. It offers the host no image, lease or command. Using the native `Renderer` instead would mean translating USD to Merlin's scene in KumiUSD, which duplicates Hydra and gives up its compatibility. Storm lends no images at all.

**The saving is bounded.** It would remove two copies of color. KumiUSD's own took a median of about 0.7 ms of GPU time at 3840×2160 and 0.2 to 0.3 ms at 1280×720, over 420 frames in each of two runs with Storm and with Merlin. The GPU was at a low clock because the window was limited by vsync, so these are high estimates; at 60 Hz a frame has 16.7 ms. Merlin's copy was not measured. Depth and ID copies would remain. This is not a [baseline](../performance/baselines.md).

Reconsider this if a baseline shows that the color copies limit a real workload. The first step would then be to ask Merlin for a way to lend its color image through its Hydra plugin. Not tried: Gaussian splats, whose targets go through other layouts, and other AOVs, GPUs and drivers.

### Decision: resize keeps waiting for an idle device

`Presenter` waits for the device to become idle when it recreates the swapchain, and only then. This stays, because the wait costs almost nothing here and the device KumiUSD borrows offers no sound replacement.

**There is no sound replacement.** The old swapchain's images and semaphores may go only when presentation has finished with them, and a frame's fence does not cover that. `VK_KHR_swapchain_maintenance1` and its EXT predecessor add a fence that does, but OpenUSD 26.08's HgiVulkan [does not enable them](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hgiVulkan/device.cpp) and takes no extensions from the host. Destroying the old swapchain a few frames later is only a guess that presentation is over.

**The wait costs almost nothing.** An experiment that is not part of the repository changed the window's size in every frame, and compared the wait with destroying the old swapchain some frames later. Medians in milliseconds, over 75 frames each, with the frame drawn while Windows handles the size change, as when the edge is dragged:

| Scene and renderer | Whole step, waiting | Whole step, destroying later | The wait itself |
| --- | --- | --- | --- |
| Fixture, Storm | 16.67 | 16.69 | 0.01 |
| Fixture, Merlin | 16.68 | 16.65 | 0.02 |
| Heavy, Storm | 45.60 | 45.68 | 0.02 |
| Heavy, Merlin | 38.85 | 38.87 | 0.02 |

The heavy scene has 4608 instances of a mesh with 9216 quads, and takes over 30 ms of GPU time. With Storm, about 40 ms of each step passed inside the call that resizes the window, before KumiUSD drew, with either method. So the GPU was already idle when KumiUSD waited. Merlin waits for its own rendering in each frame, with the same effect. Creating the swapchain took about 1 ms.

This holds for one NVIDIA GPU and driver on Windows, one window, and sizes set by the program rather than by dragging. Reconsider it if the status bar shows a noticeable idle wait on another configuration, or when several windows share the device, because resizing one would then make the others wait.

### Decision: standard Hydra only

KumiUSD renders every scene through standard Hydra, whatever the renderer. It has no native path, and none is prepared in advance.

| On the standard side, in use | Native, not used |
| --- | --- |
| Renderer plugins, found through `PlugRegistry` and driven by `UsdImagingGLEngine` | A renderer's own API, such as Merlin's `Renderer` |
| Color as a texture of the Hgi | Images, leases or semaphores handed over by a renderer |
| Render settings and render statistics, including a renderer's own keys | Linking to a renderer, or including its headers |

- **A copy inside a plugin is on the standard side.** Merlin's GPU copy happens in its Hydra plugin. KumiUSD only reads its statistics.
- **HgiVulkan's handles are not a native path either.** KumiUSD uses them after Hydra has rendered, in the same way for every renderer. That code stays in `adapters/rendering/hgi_vulkan` and `hosts/`.
- **Renderer-specific keys must be optional.** A renderer that lacks them still renders, and what it does not report is shown as not reported.

**Why.** Storm and Merlin both work this way on the [adopted OpenUSD](../reference/dependencies.md#decision-openusd-2608-and-its-abi), and with Merlin color already stays on the GPU. The one native path that was tried, direct sharing, works for Merlin's own API but [not for a USD scene](#decision-no-direct-sharing-in-m0). The [baselines](../performance/baselines.md) give no reason to add one: KumiUSD's copy, the part that was measured, takes a small share of a frame.

Reconsider this only when both hold: a baseline shows that a real workload is limited by something standard Hydra cannot avoid, and the renderer offers a public contract that still takes its scene from Hydra. Such a path would be optional, live in `adapters/rendering`, and leave the standard path in place.

### Costs found so far

- It depends on installed `hgiVulkan` headers: the command queue, its `Flush`, and the texture's image and tracked layout.
- `HGI_ENABLE_VULKAN=1` must be in the environment before the process starts. OpenUSD 26.08 [ignores the host's Hgi](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hd/rendererPlugin.cpp) when it checks whether a renderer is supported, and tests the platform's default instead, which on Windows is OpenGL. If the variable is not set, KumiUSD sets it and starts itself again, so there are two processes. It refuses to start if the variable turns Vulkan off.
- HgiVulkan 26.08 [targets SPIR-V 1.6](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hgiVulkan/shaderCompiler.cpp) but does not enable `maintenance4`, so Storm's compute shaders raise the validation error `VUID-RuntimeSpirv-LocalSizeId-06434`. The test ignores exactly this one.

## Transfer paths

| Path | Policy |
| --- | --- |
| Standard Hydra | Uses standard Hydra, Hgi and RenderBuffer. Compatibility with existing plugins comes first |
| Native GPU copy | Copies on the GPU from an image that the renderer hands over outside Hydra. [Not planned](#decision-standard-hydra-only) without a measured need |
| Direct shared resource | Samples the renderer's image under a lease. Adopted only once public contracts, safety and benefit are verified |
| External interop | Considered only if a need such as multiple devices is demonstrated |
| CPU fallback | Kept for compatibility, reference images and unsupported configurations |

KumiUSD uses [only the first](#decision-standard-hydra-only). A later fast path may use an extension of a renderer's Hydra plugin, but is never imposed on other renderers.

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
