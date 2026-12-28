# Current: M3 — Inspection and agents

**Objective:** see what the application, the renderer and the stage are doing, in the view as in usdview and as structured data, and let an agent inspect and operate a real scene by the same commands as a person.

M3 authors only to the session layer and saves nothing, as before. Later milestones are in the [backlog](backlog.md). Milestones have no version numbers or dates yet.

## Order of work

1. **Heads-up display.** Show over the view what usdview [draws there](#heads-up-display), first the renderer, its Hgi and the frame rate.
2. **Renderer controls.** Choose the AOV to view, edit the renderer's settings, and pause and stop it.
3. **Snapshots.** Read the session, the stage, the presentation and the diagnostics as [structured observations](../architecture/inspection.md), in pages where they are large, with the revision and frame that they describe.
4. **Command trace.** Record commands with their source and results, and [repeat them](../architecture/automation.md#command-trace) on a known stage.
5. **Agent adapter.** Add [permissions and approval](../architecture/automation.md#permissions), let an agent work in process, then make the [decision on the transport](backlog.md#open-decisions) and implement it.
6. **Hydra scene debugger and debug flags,** as in usdview.

The known defect with [Storm's empty viewport](../reports/2026-12-27-storm-blank-viewport.md) is still open, and makes the Storm test fail now and then. It has no place in this order yet.

### Heads-up display

What usdview 26.08 shows, from its [`stageView.py`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/usdImaging/usdviewq/stageView.py) and [`appController.py`](https://github.com/PixarAnimationStudios/OpenUSD/blob/v26.08/pxr/usdImaging/usdviewq/appController.py). The menu Display > Heads-Up Display turns each group on or off, and Ctrl+D all of them.

| Corner | Shows | At first |
| --- | --- | --- |
| Top right | The renderer, its Hgi, and the AOV unless that is color | On |
| Bottom left | *Performance:* milliseconds and FPS of `Render`, the time to paint one image, and of `Playback`, the interval between frames while the stage plays | On |
| Bottom right | The camera and the complexity | On |
| Bottom left | *GPU stats:* primitives, GPU time, and the memory and samples that the renderer reports | Off |
| Top left | *Subtree info:* the number of prims by type, and of CVs, vertices and faces, below the selected prims | Off |

To settle while implementing it:

- **What each number measures.** usdview's `Render` is the CPU time of its paint call, so its FPS is not the rate at which frames reach the screen. KumiUSD must say which of its own times it shows, and show a time that was not measured as such.
- **The status bar and the caption.** The [status bar](../architecture/gpu-presentation.md#what-the-status-bar-reports) already shows the path and frame times, and the view its size in pixels. Decide what stays where.
- **GPU stats.** usdview counts primitives and GPU time with OpenGL queries, which do not apply to Vulkan. Find out what Storm and Merlin report through standard Hydra.

## Exit criteria

- Every [parity](../requirements/usdview-parity.md) row marked M3 works, and links its test.
- People and agents perform the same operations on real scenes, by the same commands and with the same validation.
- An agent can do only what its permissions allow, and its requests, refusals and results are in the trace.
- Observing adds no readback and no wait to ordinary frames, which a test confirms by counters.
- The [open decisions](backlog.md#open-decisions) needed by M3 are made and recorded in their owning pages.
- Kumihimo gaps found on the way are [reported upstream](../requirements/kumihimo-desktop.md#reporting-upstream).
