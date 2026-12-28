# Inspection

**Status:** intended design. Of this page, only the properties of the selected prim [are implemented](stage-session.md#implemented-properties), for the UI and tests, and the native tests [verify the scene](#decision-the-scene-is-verified-apart-from-ui-replay).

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

**Why not in the replay.** Kumihimo names [recorded bindings](https://github.com/animu-sphere/kumihimo/blob/5b7dd783ca1ffc7f1a1567e680542d4dc6f1b384/docs/roadmap/backlog.md) as a possible addition. A recording with the image in it would show that the stored image is drawn again, not that it is the right one for the stage. It would also tie a recording that [must run without a renderer](https://github.com/animu-sphere/kumihimo/blob/5b7dd783ca1ffc7f1a1567e680542d4dc6f1b384/docs/architecture/replay.md) to one GPU. KumiUSD therefore does not ask for it.

**What this leaves open.** A UI recording and a scene check from different runs do not show that a certain image was on the screen at a certain step. The native tests can tell, because they read both in one process. Artifacts that are stored need the [identifiers above](#relating-observations) for it, which come with snapshots.

Reconsider this if a defect needs the UI and the scene played back together to be found or shown.
