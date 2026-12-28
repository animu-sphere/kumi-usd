# Inspection

**Status:** intended design, except for the section marked as implemented. The native tests also [verify the scene](#decision-the-scene-is-verified-apart-from-ui-replay) as described.

Inspection gives people, agents and tests one structured, read-only view of what the application is doing.

## Core invariants

- Observing does not change state, and does not add readbacks or waits to ordinary frames.
- An observation is a consistent snapshot that identifies the state it describes.
- Missing data is reported as unavailable, with a reason. It is never shown as zero or left out silently.

## What can be observed

| Area | Contents |
| --- | --- |
| USD | Prims, properties, relationships, layers, composition, variants, references, payloads, schemas, asset resolution |
| Hydra | Scene indices as far as public APIs allow, renderer settings, AOVs |
| Presentation | [Selected path, transfers, waits, fallback reason](gpu-presentation.md#resource-contract) |
| Renderer | Telemetry, GPU resources, timing and memory, where the renderer has a public diagnostics contract |
| Application | Stage session, selection, camera, time, command history |
| UI | Semantic tree, layout, focus and actions, provided by Kumihimo |
| Agent | The generation it observed, its request, the result, any refusal reason, and the changes made |

## Relating observations

Snapshots carry the identifiers that apply to them: **stage revision**, **UI generation** and **frame ID**. These let a reader connect a prim edit to the frame that first showed it, and recognize outdated observations.

## Large data

Lists and trees are paged, and expensive values such as large arrays are summarized until requested. A page names the revision it was read from. If the stage changes between pages, the reader is told instead of receiving a mixture.

## Implemented: snapshots

| Part | Code |
| --- | --- |
| Reads the session, the stage and what is in it, the presentation and the diagnostics | [`Observer`](../../libs/inspection/observer.hpp) |
| Says what a window can tell about its frames | [`Host`](../../libs/inspection/host.hpp), which the [application](../../apps/kumi-usd/main.cpp) implements |
| Keeps the last 1,000 messages that people were told | [`DiagnosticLog`](../../libs/inspection/diagnostic_log.hpp) |

| Observation | Contents |
| --- | --- |
| `session` | What the [session owns](stage-session.md#what-a-session-owns), the view, the display settings, the renderer in use with its outputs and settings, and the renderers to choose from |
| `stage` | Root layer, default prim, up axis, units, time range and rates, the number of layers in use |
| `prims` | A prim and those below it: all or some levels, by name or all, and of the kinds that are asked for |
| `properties`, `value`, `metadata`, `layers`, `composition` | About any object, selected or not, what the [property list](stage-session.md#implemented-properties) and the [inspector](stage-session.md#implemented-inspector) show about the selected one |
| `presentation` | The renderer's transfers and memory as it reports them, KumiUSD's copies, counters, and the times of the last completed frame |
| `hydra_scenes`, `hydra_prims`, `hydra_sources`, `hydra_value` | What the [Hydra scene debugger](stage-session.md#implemented-hydra-scene-debugger-and-debug-flags) shows: the scene indices, the children of a prim in one of them, the data sources of a prim, and the value of one |
| `debug_flags` | OpenUSD's debug flags, with what they print and whether they are on |
| `diagnostics` | Messages with their source, the command that they belong to, the revision after it, and the last frame before it |

- **Observing cannot change the session,** because it only has read access. It does not settle changes either: until the application has, which is once in each frame, the stage and the session are unavailable as outdated. A view that nobody has needed yet is unavailable too, since asking for it would choose it.
- **What is unavailable says why:** the request is invalid, there is no such thing, the stage has moved on, it is not measured yet, or nothing here can tell. These reasons hold no text from the asset. Diagnostics can.
- **An observation names the revision and the last frame that showed the stage,** with that frame's own revision and time and the first frame that showed this revision. While the two revisions differ, the window still shows the older state. The presentation and its times name their frames themselves.
- **A page gives the query for the next one,** which carries the revision and the time of its values. After a change of the stage it is refused, so that pages never mix. A page has at most 1,000 rows.
- **Prims are paged by path, not by number,** so a later page does not go through the earlier ones again. A page also ends after 100,000 prims, so a search can give an empty page and still go on.
- **Arrays are read by the page, to their end.** Other values, targets and knots end at the inspector's limit of 5,000 rows, and the result says if that was not everything. Metadata, layers and composition are read whole for each page.
- **Hydra is observed as it was for the last frame,** which the observation names, with the values of that frame's time. While the last frame shows an older revision of the stage, Hydra is unavailable as outdated, because it still refers to prims that may be gone.
- **A scene index has a number for its scene,** apart from the stage's revision, because its scene changes with the time too. A later page needs the number of the first one and is refused if it is another by now. While the stage plays, only values that fit on one page can therefore be read reliably. To count, a scene index that was asked about tells the observer of its changes for as long as it exists.
- **The debug flags are paged by name** and need no stage. They have no revision, so another flag can change between two pages.
- **The selection is not paged.** The session gives its size, and the first 1,000 prims and 100 instances of each.
- **Ordinary frames pay nothing.** The native tests observe everything in each of 60 frames, and check by counters that this adds no frame, copy, readback or wait for the device to become idle. The time that observing takes on the main thread was not measured.

The observations are C++ types. For [agents](automation.md#implemented-an-agent-in-process) they are written as [JSON](../../libs/automation/observation_text.hpp), which leaves out the curve of a spline but has its knots. Not implemented: UI generations and other observations of the UI, schemas, asset resolution and the history of commands, which only a [trace](automation.md#implemented-command-trace) has.

The test [`inspection`](../../tests/inspection/inspection_test.cpp) covers this without a window or GPU, and compares the pages of prims with OpenUSD's own order. The native tests check the frames, the presentation and the messages in the window.

## Verification artifacts

UI replay, command traces, USD input fixtures and scene images check different things, so they are recorded separately and can be stored together when a case needs them. In particular, Kumihimo replay and snapshots leave out external textures and what the host paints over them, so they do not verify the rendered scene, which [has its own checks](#decision-the-scene-is-verified-apart-from-ui-replay). Complete determinism of GPU rendering is not promised; scene images are compared within tolerances.

### Decision: the scene is verified apart from UI replay

The window shows two things that are made separately: the UI, and the image of the scene in it. Each is verified alone, and a third check verifies that they are joined correctly.

| Check | Shows | Done by |
| --- | --- | --- |
| The UI without the image | Layout, semantics, input, and the commands that the UI requests | The test [`ui`](../../tests/ui/ui_test.cpp), without a window or GPU. Kumihimo's replay could be used here; no test does yet |
| The image without the UI | That the renderer shows what the session says | The [native tests](../../apps/kumi-usd/main.cpp), which read the [image that a person would save](gpu-presentation.md#implemented-a-usd-scene-in-a-window), or sample the view in a captured window where no control covers it |
| The join | That the window shows this image, in its place and unstretched | The native tests, which compare each pixel of the view in a captured window with its own in the image. The heads-up display is hidden for this |

**A check of the scene** follows these rules:

- **It names its input:** the stage, the commands that changed the session, and with them the time, camera and display settings; the size in pixels; and the renderer. The [pinned dependencies](../reference/dependencies.md) and the GPU belong to the result.
- **It reads the image alone only after the renderer has converged,** and fails if it does not. A captured window is compared as it was presented, with the time that it was drawn for.
- **Its expectation is calculated, or an image from the same run,** such as the one before a change, or [usdview's](../performance/baselines.md#2026-12-28-usdview-and-kumiusd-with-real-scenes). The repository keeps no reference images: they would depend on the GPU, the driver and the renderer's version, and each update would have to be judged by eye.
- **It states its tolerance.** Where the color can be calculated, that is one to three steps of 255. Lit surfaces are checked by what must differ or stay the same.
- **An empty view must not pass.** Some of what is compared has to be the scene and not the background.

**Why not in the replay.** Kumihimo names [recorded bindings](https://github.com/animu-sphere/kumihimo/blob/d203eab1fb0337af1afeb6789bff04fc929196f1/docs/roadmap/backlog.md) as a possible addition. A recording with the image in it would show that the stored image is drawn again, not that it is the right one for the stage. It would also tie a recording that [must run without a renderer](https://github.com/animu-sphere/kumihimo/blob/d203eab1fb0337af1afeb6789bff04fc929196f1/docs/architecture/replay.md) to one GPU. KumiUSD therefore does not ask for it.

**What this leaves open.** A UI recording and a scene check from different runs do not show that a certain image was on the screen at a certain step. The native tests can tell, because they read both in one process. Artifacts that are stored need the [identifiers above](#relating-observations) for it, which [snapshots](#implemented-snapshots) carry. Nothing stores such artifacts yet.

Reconsider this if a defect needs the UI and the scene played back together to be found or shown.
