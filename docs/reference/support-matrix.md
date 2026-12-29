# Support matrix

This page is the answer to "what works now?". Plans are in the [roadmap](../roadmap/current.md).

| Status | Meaning |
| --- | --- |
| Validated | Implemented, and exercised in the stated configuration with linked evidence |
| Implemented | The code exists, but the stated configuration has not been exercised |
| Unvalidated | Intended or possible. Not implemented or tried; no claim is made |
| Out of scope | Not planned |

KumiUSD opens a USD stage from the command line or a file dialog, or again from disk, and shows it, rendered by Storm, Merlin or Lotus, inside a Kumihimo UI. It can play, scrub and step through the stage's time range or a part of it, and it reports the presentation path, waits and GPU times. Prims can be browsed, searched by name and selected in a tree, and the properties of the selected prim are listed with their values at the current time. The value, metadata, layer stack and composition of the selected prim or property are shown. The camera can orbit, pan, zoom, frame the selection and return to the first view. A click in the view selects prims, models, instances or prototypes, and the selection is highlighted. The stage can be viewed through its cameras, with other shading modes, complexities, purposes, lights and backgrounds, and the image can be saved or copied. A heads-up display names the renderer, the camera and the measured frame times, and on request the GPU memory and what the selection contains. The renderer's other outputs, such as depth and IDs, can be shown, and its settings edited. Another renderer can take over in the open window. With optional plugins, files with Gaussian splats open too, and Merlin draws them.

## Platforms

| Configuration | Status | Notes |
| --- | --- | --- |
| Windows x64, Vulkan | Validated for one window with a USD scene | First target. See [below](#window-with-a-usd-scene) |
| macOS, Metal | Unvalidated | Considered later |
| Linux, Vulkan | Unvalidated | Considered later |

## Window with a USD scene

[What is implemented](../architecture/gpu-presentation.md#implemented-a-usd-scene-in-a-window) was exercised by the tests `native.storm_scene_window` and `native.merlin_scene_window` on 2026-12-28:

| | |
| --- | --- |
| GPU and driver | NVIDIA RTX A5000, 597.16 |
| OS | Windows 11 Pro 10.0.26300 |
| Build | Release, MSVC 19.40 (v143), with the [pinned dependencies](dependencies.md) |
| Validation layers | 1.3.290 and 1.4.350, with synchronization validation; no errors except [one known in HgiVulkan](../architecture/gpu-presentation.md#implemented-a-usd-scene-in-a-window) and, with 1.3.290 only, [one that is not a hazard](../architecture/gpu-presentation.md#decision-picking-reads-the-gpu-on-demand), and [one more with each layer](../architecture/gpu-presentation.md#outputs-other-than-color) while the depth is shown |
| Scene | A [fixture](../../tests/fixtures/flat_shapes.usda) with three flat emissive meshes, one animated |
| Display scale | 100% |

Known defect: with Storm, the viewport sometimes shows only its background after a stage is opened or soon after, and more frames do not bring the scene back. The cause is unknown. [The report](../reports/2026-12-27-storm-blank-viewport.md) says what was seen and tried. Also with Storm, a scene is sometimes [lit wrongly](../reports/2026-12-28-storm-wrong-lighting.md) after the camera has jumped. [Another report](../reports/2026-12-28-openusd-defects.md) collects defects of OpenUSD that KumiUSD works around or accepts.

A lit scene with Z up was also viewed by eye with Storm, not compared with a reference.

Two [published scenes](../performance/workloads.md#published-scenes), the Kitchen Set and the Open Chess Set, were also rendered with Storm and Merlin on 2026-12-28, without validation layers. At one time code of each, the view [matched usdview's](../performance/baselines.md#2026-12-28-usdview-and-kumiusd-with-real-scenes). They have textures, MaterialX materials and some transparent prims. The panels, picking and agents were exercised with them [as follows](#agents).

Not exercised: large scenes, other GPUs, other display scales, moving between monitors, several windows, HDR, device loss and IME. Resizing was driven by the test, not by dragging the window's edge.

## Stage session and commands

[One stage session](../architecture/stage-session.md#implemented-one-session) and [its commands](../architecture/commands.md#implemented-commands) are Validated by the test `workbench` on 2026-12-27, with the build and OS above and without a window, GPU or Kumihimo. The stages were the fixture and small layers in memory. Keeping what a change cannot affect was checked there against reading everything again, over random edits of prims, properties, variants, payloads and instances. Skeletons, point instancers and layer changes from outside were not part of those edits.

## Opening and reopening

[Opening another stage and reopening the current one](../architecture/stage-session.md#implemented-opening-and-reopening) are Validated by the test `workbench` without a window or GPU, and by the native tests above in the window, on 2026-12-27. Layers that changed, disappeared and broke, a layer that another stage had loaded, and a path with Japanese characters were exercised. The tests replace the file dialog. The dialog itself was tried once by a script: cancelling it, and choosing a valid and a broken file.

Not exercised: production stages, layers other than `.usda`, value clips, asset resolvers other than the default, and files on a network.

## Loading

[Reloading layers, loading and unloading payloads, and opening a stage in part](../architecture/stage-session.md#implemented-loading) are Validated by the test `workbench` without a window or GPU, on 2026-12-27. The native tests above also unload, load and reload a scene in the window, with Storm and Merlin. Nested, missing and instanced payloads, and layers that changed, broke, disappeared and appeared were exercised. The options `--unloaded` and `--mask` were tried by hand with Storm on the fixture, which has no payloads.

Not exercised: production stages, the time that loading takes, textures and value clips that changed on disk, and unloading while the stage plays.

## Whole workflow

Opening a stage from the menu, searching, selecting, inspecting, framing and resetting the view, one after the other and by input to the window only, is Validated by the native tests above, with Storm and Merlin, on 2026-12-27. The stage was the fixture, all input was injected, and the file dialog was replaced by a given path.

## Prim tree

The [prim tree](../architecture/stage-session.md#implemented-prim-tree) is Validated by the tests `workbench` and `ui` without a window or GPU, and by the native tests above in the window, on 2026-12-28. Expanding, selecting one or several prims by pointer and keyboard, searching, scrolling, and showing or hiding each kind of prims were exercised. In the window, only undefined prims were shown and hidden. Expanding to a level, expanding all and collapsing all were exercised on 2026-12-29, in the window from the menu and with injected Alt and digit keys; the time this takes on a large stage was not measured. Showing and searching by display names was exercised on the same day; in the window, only its menu item. Changing visibility and guides by a press in the columns was exercised, in the window only the visibility of one prim and its removal from the session. The items for visibility in the Edit menu were exercised on 2026-12-29: in the window Make Visible, Make Invisible and Remove Session Visibility by the menu, and all five by their keys. Activating and deactivating a prim by the menu was exercised there too, and so was a model drawn as its bounds and its origin. The mode cards was only chosen, not drawn. Scrolling sideways by a wheel event and by dragging the scrollbar is tested without a window, and was tried once in the window, which no test covers. The same holds for resizing columns with the pointer. The largest stage in the tests had 20,000 prims below one parent, and in the [measurements](../performance/baselines.md#2026-12-27-prim-tree-and-properties) 100,000. All input was injected.

Not exercised: production stages, a real wheel or keyboard, an IME, and pasting into the search, which has no clipboard yet.

## Properties

The [property list](../architecture/stage-session.md#implemented-properties) is Validated by the tests `workbench` and `ui` without a window or GPU, and by the native tests above in the window, on 2026-12-27. Attributes, relationships, connections, animated, missing and blocked values, an array of a million integers, malformed text and 5,000 properties on one prim were exercised.

Not exercised: production stages, value clips, splines, and animated arrays that are large. Values cannot be copied or edited.

## Inspector

The [inspector](../architecture/stage-session.md#implemented-inspector) is Validated by the tests `workbench` and `ui` without a window or GPU, on 2026-12-27. The native tests above show the layers of a prim and select a property in the window, but do not open the Value and Composition tabs. An array of a million integers, slices, texts, matrices, targets and a spline with a jump in its value were exercised. All input was injected.

Not exercised: production stages, looping splines, splines in value clips, large animated arrays while the stage plays, and the time that reading a deep composition takes. The curve's image is not checked by a test; it was looked at once. The rows were not compared with usdview's automatically.

## Variants

[Showing and switching variants](../architecture/stage-session.md#implemented-variants) is Validated by the tests `workbench` and `ui` without a window or GPU, and by the native tests above in the window with Storm and Merlin, on 2026-12-28. Several sets on one prim, sets without a selection, missing sets and variants, a variant with a broken reference, instances, resetting, reloading and reopening were exercised. All input was injected.

Not exercised: production stages, the time that switching takes, nested variant sets, variant fallbacks from plugins, and switching while the stage plays.

## Camera

The [camera](../architecture/stage-session.md#implemented-camera) is Validated by the tests `workbench` and `ui` without a window or GPU, and by the native tests above in the window, on 2026-12-27. Perspective and orthographic cameras, stages with Y and with Z up, taking over from camera prims, and the mouse buttons, wheel and F key were exercised. All input was injected.

The panel for the field of view and the clipping planes is Validated by the same tests, with Storm and Merlin, on 2026-12-28. The far plane and the field of view were checked by pixels, the near plane only by the camera's numbers. Moving the panel and closing it with Escape are Validated by the test `ui`, on 2026-12-29, with injected input.

The locked aspect ratio, the camera masks, the frame and the reticles are Validated by the same tests, with Storm and Merlin, on 2026-12-28. By pixels, the edge of a full mask, a partial mask and one reticle of a free camera were checked; the frame, the other reticles and the ratio of a camera prim were checked only by the layout and by numbers.

[Toggle Framed View](../architecture/stage-session.md#implemented-camera) and the [viewer-only mode](../architecture/commands.md#menus-and-shortcuts) are Validated by the same tests, with Storm and Merlin, on 2026-12-28. The views were compared by the camera's numbers, and the mode by the layout. All input was injected. Not exercised: the mode together with a waiting request of an agent.

Not exercised: a real mouse, production stages, and the time it takes to measure the bounds of a large stage.

## Picking

[Picking, the highlight and the information under the pointer](../architecture/stage-session.md#implemented-picking) are Validated by the tests `workbench` and `ui` without a window or GPU, and by the native tests above in the window with Storm and Merlin, on 2026-12-28. Meshes, point instances and native instances in every mode, Shift and Control, the background, and a highlight across changes of the stage were exercised. In the [measurement](../performance/baselines.md#2026-12-28-picking), both renderers gave the same answers at 50 points of each scene. All input was injected.

Not exercised: a real mouse, production stages, nested point instancers in the window, curves and points, and renderers other than Storm and Merlin. With Merlin, a highlighted frame takes [12 to 77 ms](../performance/baselines.md#2026-12-28-kumihimo-0115-and-merlin-0186).

## Gaussian splats

Opening splat files through the [USD 3DGS plugins](../integrations/openusd-plugins.md#usd-3dgs-plugins) 0.13.0 and showing them with Merlin 0.18.10 is Validated by the test `native.gaussian_splats` on 2026-12-29, in the [configuration above](#window-with-a-usd-scene) with the validation layer 1.3.290. Exercised were:

- a [fixture](../../tests/fixtures/splats.usda) with a wall and three splats, whose pixels were compared with calculated ones: over the background, before the wall and behind it, with Merlin's preparation on the CPU and on the GPU, and with their colors taken as linear and as sRGB;
- picking splats, and the wall before them;
- one or two files of each format, for SPZ versions 2 and 4 and SOG versions 2 and 3: they open and something is drawn;
- a `.splat` file that changes on disk and is reloaded, at a path with Japanese characters, and a PLY file without splats;
- Storm, which draws no splats.

A stage that needs a missing format is Validated by the test `workbench`. On the same day, plugins built for OpenUSD 26.05 were tried once by hand: they did not load, and the rest of the stage was shown. A truncated PLY file was refused with the plugin's reason. Two captures of a cactus with 142,000 and about two million splats were opened once by hand, and looked at.

Limits: splats with linear colors look too dark until [a setting](../integrations/openusd-plugins.md#usd-3dgs-plugins) is turned off, and selected ones are not highlighted.

Not exercised: a comparison of a capture with its photos or another viewer, view-dependent color against calculated values, unpacked SOG files, SPZ versions 1 and 3, payloads and instances of splats, outputs other than color, frame times and larger captures.

## Package

The [package](../guides/build.md#package) is Validated on the computer that built it, by [`packaging/check.py`](../../packaging/check.py) on 2026-12-29, in the [configuration above](#window-with-a-usd-scene) without validation layers. It ran from a path with a space and Japanese characters, with only Windows in `PATH`:

- Storm drew the fixture and a MaterialX material, Merlin the fixture and a splat file, and Lotus the fixture. The images were the same as those of the build.
- Every DLL came from the package or from Windows. For this the validation layer was disabled, which Lotus [turns on](../integrations/openusd-plugins.md#hydra-lotus) where a Vulkan SDK is installed.
- The place of MaterialX's library that the OpenUSD SDK has built in was made invalid, because it can exist on that computer.

This was repeated on the same day with the [current OpenUSD SDK](dependencies.md#openusd-sdk), which all tests of `ctest --preset windows-release` also passed. With Merlin 0.18.10 the check was repeated once more, and the tests passed too, that of Merlin at the second try after a [known error of OpenUSD](../architecture/gpu-presentation.md#decision-picking-reads-the-gpu-on-demand).

The published package of [0.2.0](https://github.com/animu-sphere/kumi-usd/releases/tag/v0.2.0), which the [release workflow](../guides/release.md) made on a GitHub-hosted runner, passed this check, with Lotus, on that computer on 2026-12-29, after it was downloaded from the release. So did the packages of the two dry runs before it.

The published package of [0.1.0](https://github.com/animu-sphere/kumi-usd/releases/tag/v0.1.0), which the [release workflow](../guides/release.md) made on a GitHub-hosted runner with the earlier build of the SDK, passed the same check, then without Lotus, on that computer on 2026-12-29, after it was downloaded from the release. So did the package of the dry run before it.

Tried by hand on 2026-12-28, with Merlin 0.18.8: starting without a stage and cancelling the dialog, a stage that does not exist, and `kumi-usd-mcp`.

On the same day, a person was asked to try that package on another computer, or with a new Windows account, and reported that it works. Which of the two it was, the GPU and what was tried are not recorded.

Not known to be exercised: other GPUs, and dropping a file on the program. Not exercised: Lotus on a GPU that does not trace rays, and OpenUSD plugins that are written in Python, which cannot work because the package has no Python modules.

## OpenStrata Formation

Starting KumiUSD as a component of a [Formation](../integrations/openusd-plugins.md#start-kumiusd-from-another-project), with `ost` 0.23.21, was run by hand on 2026-12-28, in the [configuration above](#window-with-a-usd-scene) with the validation layer 1.3.290. The components were KumiUSD, Merlin 0.18.8 and the USD 3DGS plugins 0.13.0, each packed on the same computer:

- `ost formation run` passed the checks of `native.gaussian_splats`.
- The checks of `native.storm_scene_window` and `native.merlin_scene_window` passed in the environment that `ost formation env` gives. The renderer made for the tests, which they need, was added to it.
- The published package of Merlin 0.16.6, built for a runtime without Vulkan, was refused before KumiUSD started.

On 2026-12-29, with `ost` 0.23.22 and KumiUSD declared as a `tool` instead of a `renderer`, the same components passed the first two of these again. The lock file records the kind `tool`.

On the same day, with `ost` 0.23.23 and a build of the SDK, `sha256:6d1516cb…`, that differs from the [current one](dependencies.md#openusd-sdk) only by lacking one license text, KumiUSD, Merlin 0.18.9 and the USD 3DGS plugins 0.13.0 were packed again and passed the first two of these. From the second start on, the unpacked runtime was used again, and a file added to it was refused.

Not exercised: another computer, components from a registry, and other renderers and plugins.

## Display and images

[The display settings](../architecture/stage-session.md#implemented-display), the [choice of a camera](../architecture/stage-session.md#implemented-camera), and saving and copying the image are Validated by the tests `workbench` and `ui` without a window or GPU, and by the native tests above in the window with Storm and Merlin, on 2026-12-28. The scene was a small stage with flat meshes and one red distant light. A saved PNG was read again and compared with the view. The native tests replace the save dialog and the clipboard. Both were tried once by a script on Windows, with the dialog's suggestion accepted, along with JPEG files and a path with Japanese characters. All input was injected.

Bounding boxes are drawn with Storm only. Their look, and that of the lines and points, was checked by eye once, not against usdview.

Not exercised in the window: Flat Shaded, Geom Smooth and Geom Flat, a dome light on a stage with Z up, and boxes while the stage plays. Not exercised at all: production stages, a stage's own dome light and textures, the time it takes to measure the boxes of a large selection or to read a large image, pasting into other applications, and replacing a file in the dialog.

## Heads-up display

The [heads-up display](../architecture/stage-session.md#implemented-heads-up-display) is Validated by the tests `workbench` and `ui` without a window or GPU, and by the native tests above in the window with Storm and Merlin, on 2026-12-28. Each group and its corner, Ctrl+D, figures that were not measured or reported, and counts of animated, broken and instanced prims were exercised. All input was injected.

Not exercised: production stages, the time it takes to count a large one, renderers that report samples, and whether the memory that Storm reports is what the GPU uses.

## Renderer controls

The [renderer controls](../architecture/stage-session.md#implemented-renderer-controls) are Validated by the tests `workbench` and `ui` without a window or GPU, and by the native tests above in the window with Storm and Merlin, on 2026-12-28. Depth, IDs and Merlin's normals were compared with calculated colors on two flat squares that face the camera; the other outputs, such as Storm's normals, were only shown. One setting that is on or off and one number were changed with each renderer, and Merlin's exposure was seen in the pixels. All input was injected.

Pausing and stopping is Validated only with a renderer made for the tests, in `native.renderer_controls`. Storm and Merlin do not support it, and no other renderer was tried.

[Switching the renderer](../architecture/stage-session.md#implemented-renderer-controls) is Validated by the same tests, on 2026-12-28. In the window, Storm and Merlin each gave way to the renderer made for the tests, and came back with their settings and with the same pixels, including the highlight. Storm also gave way to Merlin. A renderer that does not start was tried, and left the one in use as it was.

Not exercised: production stages, how long switching takes and how much GPU memory it leaves behind, switching while the stage plays, normals in other directions, the effect of the other settings, and a comparison with usdview's images.

## Hydra scene debugger and debug flags

[Both](../architecture/stage-session.md#implemented-hydra-scene-debugger-and-debug-flags) are Validated by the tests `workbench` and `ui` without a window or GPU, and by the native tests above in the window with Storm and Merlin, on 2026-12-28. Containers, vectors, blocks, arrays and single values, changed and removed prims, choosing an input, and a renderer's scene index that goes away were exercised. All input was injected.

Not exercised: production stages, large scenes and the time that reading them takes, choosing an input of the renderers' own scene indices in the panel, what the flags print, and a comparison with usdview.

## Snapshots

The [snapshots](../architecture/inspection.md#implemented-snapshots) are Validated by the test `inspection` without a window or GPU, and by the native tests above in the window with Storm and Merlin, on 2026-12-28. Paging through prims of every kind, prototypes, a stage of 100,000 prims, an array of 12,345 elements, changes between pages, and messages that are dropped were exercised. In Hydra, these were pages, changes between them, two scene indices in turn, one that goes away and a stage that is ahead of the last frame. In the window, a matrix was read after each of 60 frames, and each of the 20 scene indices behind Storm was asked for the children and the data sources of its root. Only tests read them so far.

Not exercised: production stages, the time that observing takes, deeper prims in the inputs of the renderers' scene indices, and what an observation says while the window is minimized.

## Agents

The [agent interface](../architecture/automation.md#implemented-an-agent-in-process) and [MCP](../architecture/automation.md#implemented-mcp-for-the-open-window) are Validated on 2026-12-28: by the tests `automation`, `agent` and `ui` without a window or GPU, and by the native tests above in the window with Storm and Merlin. Every operation, each permission, approval, denial, withdrawal, outdated requests, the limits, asset text in every observation, the trace of all this, the hidden user interface, several clients at a time, and a connection that ends and begins again were exercised. The protocol and the pipe are Kumihimo's, which tests them.

On 2026-12-28, a person's input and an agent also [did the same 17 steps](../architecture/automation.md#a-person-and-an-agent-on-the-same-scene) on the Kitchen Set and the Open Chess Set, with Storm and Merlin, each without validation and with the layer 1.3.290. All states and commands were the same, and at most 0.01% of the pixels differed, except in 3 of 26 runs of the Chess Set with Storm, which showed the [wrong lighting](../reports/2026-12-28-storm-wrong-lighting.md). All input was injected. In a run without validation, an agent's reply took 3 ms in the median and at most 0.3 s, and the largest had 240 KiB, for 1,000 prims. This was one run and no benchmark.

| Client | Status |
| --- | --- |
| MCP's Python SDK 2.4.1, with version 2026-07-28 | Tried once by hand: connected and called without a window, then listed the tools of a window that opened meanwhile and permitted nothing, and called two |
| The same, with version 2025-11-25 | Tried once by hand: the same |
| Claude Code 2.1.358 with the model Claude Sonnet 5.6, on the Open Chess Set with Merlin | Tried once by hand on 2026-12-28, [as told below](#a-language-model-as-the-agent) |
| Other clients and models | Not exercised |

With Kumihimo 0.11.11, the test `agent` starts `kumi-usd-mcp` before anything listens, begins with a handshake (version 2025-11-25) and gets an empty list. Once agents can connect, it is told to list the tools again without a call, and then has KumiUSD's 19 tools. The clients in the table were tried with 0.11.6 and not again.

Also not exercised: another user's or an elevated process, production stages, and the size and time of replies on them.

### A language model as the agent

In one trial, a person set the permissions and approved in the window with a real mouse, and the model had no tools but those of KumiUSD.

- **Without permission** its three attempts to read were refused, and it told the person to allow reading in the Agent menu.
- **With permission to read and to change the view,** it found the black king by its name, selected and framed it. It zoomed in further, saw from the numbers that this cropped the king, and undid it.
- **A variant had to be approved.** The model went on reading while the request waited, asked for the result later, and saw the new revision.
- **Unloading a payload was not permitted,** and it reported the refusal after one attempt.
- **It cannot see the image,** which it said itself. It judged the view by the camera's numbers.

The trace has the approval, and the refused request to unload. This is one trial with one scene and says little about other tasks. Text in an asset that is written to mislead a model was not tried.

## Command trace

The [command trace](../architecture/automation.md#implemented-command-trace) is Validated by the test `automation` without a window or GPU, and by the native tests above in the window with Storm and Merlin, on 2026-12-28. Writing and reading every command, repeating refused, failed and outdated ones, a stage at another place, changed files, other changes of the stage, and a file that was cut off were exercised. The options `--trace` and `--repeat` were tried once by hand with Storm.

Not exercised: production stages, the time that reading their files again takes, traces from another version or computer, and a full disk.

## Timeline

The [timeline](../architecture/stage-session.md#implemented-timeline) is Validated by the tests `workbench` and `ui` without a window or GPU, and by the native tests above in the window, on 2026-12-28. Stepping, scrubbing, typing a time, and setting the playback range were exercised, also with frames of half a time code, a stage without a time range and one of nine million frames. All input was injected.

Not exercised: a real mouse and keyboard, production stages, and how smooth scrubbing is on a heavy scene.

## Presentation paths

| Path | Status |
| --- | --- |
| Standard Hydra | Validated with Storm and Merlin in the configuration above, for color and the [outputs they list](#renderer-controls). Its image reaches the UI by a copy on the GPU, which the application [reports](../architecture/gpu-presentation.md#what-the-status-bar-reports) with its waits. With Merlin, the test confirms by Merlin's counters that its own bridge also copies on the GPU only |
| CPU fallback | Unvalidated |
| Native GPU copy | Unvalidated and not implemented. KumiUSD [uses standard Hydra only](../architecture/gpu-presentation.md#decision-standard-hydra-only) |
| Direct shared resource | Unvalidated and not implemented. M0 [does not adopt it](../architecture/gpu-presentation.md#decision-no-direct-sharing-in-m0) |
| External interop | Unvalidated |

## Renderers and plugins

| Renderer | Without splats | With the USD 3DGS plugins 0.13.0 |
| --- | --- | --- |
| Storm | Validated, with the [known defects](#window-with-a-usd-scene) | Draws no splats, and says nothing about it |
| [Hydra Merlin](../integrations/openusd-plugins.md#hydra-merlin) 0.18.10 | Validated. [Implicit shapes](#implicit-shapes) were only looked at | [Validated](#gaussian-splats) |
| [Hydra Lotus](../integrations/openusd-plugins.md#hydra-lotus) 0.11.1 | Validated for [what is listed below](#hydra-lotus), with its [known limits](../integrations/openusd-plugins.md#hydra-lotus) | Not tried |

This is for the configuration above, within its limits. All other renderers and plugins are Unvalidated. What happens when a plugin is missing or does not fit is told [with the plugins](../integrations/openusd-plugins.md#usd-3dgs-plugins). The candidates, and what must be checked before claiming support, are in [OpenUSD plugins and renderers](../integrations/openusd-plugins.md).

### Implicit shapes

A stage with one each of `Sphere`, `Cube`, `Cone`, `Cylinder`, `Capsule` and `Plane` was rendered with `usdrecord` on 2026-12-29, not with KumiUSD, and looked at. Merlin 0.18.10 and Lotus 0.11.1 draw all six in the places where Storm does. Merlin 0.18.9 and Lotus 0.11.0 drew none of them.

Not exercised: these shapes in the window of KumiUSD, picking them, and materials on them.

### Hydra Lotus

Exercised by the test `native.lotus_scene_window` on 2026-12-29, in the [configuration above](#window-with-a-usd-scene) and with the same fixture. A still view came to rest after 64 samples, and after 16 once that was set. The pixels of shapes that only emit light were compared with calculated colors: at two times, in the frame after playing, at two more window sizes, and after Storm had taken over for a moment. The image that lights a stage without lights was hidden. A click selected nothing.

A stage with a rectangular light, a dome and rough and metallic meshes was looked at once, and not compared with a reference.

Not exercised: textures and MaterialX, published scenes, the other outputs, the settings besides the number of samples, performance, and other GPUs. Lotus needs a device that traces rays.

usdview workflows are tracked in [usdview parity](../requirements/usdview-parity.md).
