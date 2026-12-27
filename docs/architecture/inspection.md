# Inspection

**Status:** intended design. Of this page, only the properties of the selected prim [are implemented](stage-session.md#implemented-properties), for the UI and tests.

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

UI replay, command traces, USD input fixtures and scene images check different things, so they are recorded separately and can be stored together when a case needs them. In particular, Kumihimo replay and snapshots currently leave out external textures and their overlays, so they do not verify the rendered scene. Complete determinism of GPU rendering is not promised; scene images are compared within tolerances.
