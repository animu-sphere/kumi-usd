# Defects found in OpenUSD 26.08

**Status:** open in OpenUSD, worked around or accepted in KumiUSD. Not reported to OpenUSD yet, except for [one that is fixed there](#usdrecord-does-not-find-storm-by-its-name). Written on 2026-12-28, and added to on 2026-12-29.

This page collects what KumiUSD met in OpenUSD itself, so that it can be reported there and checked again when the pin moves. The first two were found with the [renderer's other outputs](../architecture/gpu-presentation.md#outputs-other-than-color), and the third with [Gaussian splats](../integrations/openusd-plugins.md#usd-3dgs-plugins). They are described here in full. The others are described where KumiUSD deals with them.

The configuration is that of the [support matrix](../reference/support-matrix.md#window-with-a-usd-scene): OpenUSD 26.08 from the pinned package, HgiVulkan, an RTX A5000 with driver 597.16, and Windows 11. All but the one with `usdrecord` were seen through KumiUSD, and none of those was tried in usdview or with OpenGL.

## HgiVulkan does not wait for a resolved depth image

**Seen.** With Storm and an output such as depth or IDs in the view, the validation layer 1.4.350 with synchronization validation reports a write after write on the image `AOVs/depth`:

- the first write is the store at the end of a render pass, with `VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT` in `VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT`;
- the second is a layout transition by `vkCmdPipelineBarrier`, which does not wait for that stage.

The layer 1.3.290 does not report it. Merlin, which does not draw through Hgi, is not affected.

**Cause, from the source.** Storm draws with several samples and resolves the depth at the end of the pass. Vulkan counts a resolve as output of color, also for depth. [`HgiVulkanTexture::SubmitLayoutChange`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hgiVulkan/texture.cpp) takes the stage from the old layout instead: for `VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL` it waits for `VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT` and `VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT` only. `HdxVisualizeAovTask` calls it before it samples the depth.

**Effect.** The GPU may change the layout, and then read, before the resolve is done. No wrong pixels were seen: the native tests compare the depth of two squares with calculated values, and they matched.

**A possible fix,** not tried: also wait for the color attachment output and its writes when a depth image leaves that layout. The barriers for a depth resolve texture in [`graphicsCmds.cpp`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hgiVulkan/graphicsCmds.cpp) and the one before a copy to the CPU in [`blitCmds.cpp`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hgiVulkan/blitCmds.cpp) name the same stage, and may need the same.

**In KumiUSD.** Nothing works around it. The native tests ignore exactly this report.

## HdxVisualizeAovTask filters integer IDs after it has shown depth

**Seen.** Showing depth first and then the prim IDs, with the same engine, raises `VUID-vkCmdDrawIndexed-magFilter-04553`: an image with an integer format is sampled with a linear filter. In the other order there is no error.

**Cause, from the source.** [`HdxVisualizeAovTask::_CreateSampler`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/imaging/hdx/visualizeAovTask.cpp) chooses a linear filter for float formats and the nearest texel for others, but returns early once it has a sampler, also when the format has changed since.

**Effect.** Vulkan leaves the result undefined. Whether the colors of the IDs were wrong was not checked.

**A possible fix,** not tried: make the sampler again when the format of the input changes from float to integer.

**In KumiUSD.** The IDs are rendered once before the first other output, because a sampler made for them suits all outputs. This can go when the task is fixed.

## Selected Gaussian splats are not highlighted

**Seen.** With Merlin, a click finds a prim of the type `ParticleField3DGaussianSplat`, but once selected it is not highlighted. A mesh in the same scene is.

**Cause.** [`UsdImagingSelectionSceneIndex`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/usdImaging/usdImaging/selectionSceneIndex.cpp) marks only prims of the types that its function `_PrimTypeSupportsSelection` lists, and `particleField` is missing there. OpenUSD's debug flag `HDX_SELECTION_SETUP` shows an empty selection. With `USDIMAGINGGL_ENGINE_ENABLE_SCENE_INDEX=0`, which avoids this scene index, the same splats were highlighted with the expected color.

**Effect.** The view does not show that splats are selected. The tree does.

**A possible fix,** not tried: add `particleField` to the list.

**In KumiUSD.** Nothing works around it. That variable would change how all of a stage reaches Hydra. The test `native.gaussian_splats` expects no highlight, so it fails when OpenUSD is fixed.

## usdrecord does not find Storm by its name

**Seen.** With Merlin or Lotus installed, `usdrecord --renderer Storm` and `--renderer GL` render with one of those instead, without a warning. Only the line `Renderer plugin:` of the output tells.

**Cause, from the source.** [`rendererArgs.py`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/usdImaging/usdAppUtils/rendererArgs.py) turns `Storm` into `GL`, but then looks for a renderer whose display name is `GL`, while the engine calls it `Storm`. Nothing is found, so the default renderer is used.

**Instead,** name the plugin: `usdrecord --renderer HdStormRendererPlugin`.

**Upstream.** Fixed on `dev` by [`bf7e5de`](https://github.com/PixarAnimationStudios/OpenUSD/commit/bf7e5debebd0dcfd947e9aafc081e275c61ddc27). 26.11.1 does not have the fix.

**In KumiUSD.** No effect: it takes plugin IDs only, and refuses unknown ones. usdview finds Storm by both names, so the [comparison](../performance/baselines.md) with it is not affected.

## Found earlier

| Defect | Effect | Described with |
| --- | --- | --- |
| HgiVulkan targets SPIR-V 1.6 without enabling `maintenance4` | Storm's compute shaders raise `VUID-RuntimeSpirv-LocalSizeId-06434` | [Costs found so far](../architecture/gpu-presentation.md#costs-found-so-far) |
| On Windows, MaterialX opens its standard library by a name in the process's code page, but gets it in UTF-8. If OpenUSD lies at a path with other characters, MaterialX materials look wrong, without a message | KumiUSD's manifest makes UTF-8 its code page | [`utf8.manifest`](../../apps/kumi-usd/utf8.manifest) |
| Whether a renderer is supported is tested with the platform's default Hgi, not the host's | A host with Vulkan must set `HGI_ENABLE_VULKAN` before it starts | [Costs found so far](../architecture/gpu-presentation.md#costs-found-so-far) |
| HgiVulkan reads back through a buffer allocated for uploads | Readbacks through Hgi are slow | [Picking](../architecture/gpu-presentation.md#decision-picking-reads-the-gpu-on-demand) |
| `HdxColorizeSelectionTask` never initializes `texelSize` | Now and then an error for `OutlineFragment`; from the source, not confirmed by a debugger | [Picking](../architecture/gpu-presentation.md#decision-picking-reads-the-gpu-on-demand) |
| The same task never highlights anything if its first image was drawn with the highlight disabled | The highlight must always be enabled | [Picking](../architecture/gpu-presentation.md#decision-picking-reads-the-gpu-on-demand) |
| The index of a selected point instance is ignored | The whole instancer is highlighted | [Picking](../architecture/gpu-presentation.md#decision-picking-reads-the-gpu-on-demand) |

Two known limits are not counted as defects: `HdxVisualizeAovTask` reads the depth back to the CPU in every frame, which a comment in its source says should become a compute shader, and `HdxBoundingBoxTask` draws with Storm only. The [empty viewport with Storm](2026-12-27-storm-blank-viewport.md) is not listed either, because its cause is unknown.

## Upstream

The code behind the first two is the same on OpenUSD's `dev` branch at [`c906570`](https://github.com/PixarAnimationStudios/OpenUSD/commit/c90657089762f2031ee24a0f253b545c18c53840), read on 2026-12-28 and not run. For the third, 26.11.1 and `dev` ask `HdPrimTypeIsGprim` instead of the list, and that does not know `particleField` either. The others were not compared with `dev`. A search of OpenUSD's issues for the names of the two tasks and for `HgiVulkan depth resolve`, `LocalSizeId` and `ParticleField highlight` found none about these defects.

## Next steps

1. Reproduce the first three without KumiUSD, in usdview with HgiVulkan or a small program, and report them to OpenUSD.
2. When the pin moves, check each defect again, and remove the workarounds and the exceptions in the native tests that are no longer needed.
